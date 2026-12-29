// WinUI memory breakdown scenes. One scene per process, chosen by --scene.
//
//   --make-images <dir> [--image-count N]   write test images, then exit
//   --scene calibration|blank|rich --out <dir>
//     --assets <dir>          images from --make-images (needed when images are used)
//     --image-count N         number of Image elements (rich default 4)
//     --images distinct|shared
//     --decode render|full    decode to element size, or force 1920 wide
//     --extra-text N          extra TextBlocks
//     --big-collection N      one brush with N gradient stops, held in a Tag and never drawn
//     --stored-images N       N image files (needs --assets) that XAML holds in its image store and no element uses
//     --with-calibration      also make the calibration allocations in a XAML scene
//     --settle-ms N           quiet time before the memory check starts (default 3000)
//     --remove                after "settled", wait for the "next" event, remove the
//                             content, settle again and report "idle"
//     --fail-post             before "settled", make XAML's next DeferredInvoke allocation on another thread fail (a memory
//                             map request makes one). Then show a ContentDialog at once and report how often it opened
//                             within 5 seconds, as "posted". Needs content, such as --extra-text 5.
//   --scene idle-core --out <dir>
//     no window; takes the XAML core to idle and back, using XAML's test hooks. Phases are ready, down and up.
//     Between them it waits for the events "go-down" and "go-up".
//
// For each phase the app writes <out>\<phase>.json, then sets the manual-reset event
// Local\WinUIMemBreakdown_<pid>_<phase>. Phases are launch, settled, idle and failed.
// Settled and idle wait for loads and images, then a fixed quiet time, then a
// private working set that stayed within 128 KB for 3 seconds. That last wait is capped at 30
// seconds; "stable" in the phase file is false if the cap was reached. Memory was seen to drop
// by a few MB about 3 seconds after loading, which a fixed wait alone can miss.
// This does not prove that all compositor or driver work has finished.

#include <windows.h>
#include <malloc.h>
#include <unknwn.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <psapi.h>

#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

#undef GetCurrentTime

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.UI.Xaml.Interop.h>
#include <winrt/Microsoft.UI.Dispatching.h>
#include <winrt/Microsoft.UI.Windowing.h>
#include <winrt/Microsoft.UI.Xaml.h>
#include <winrt/Microsoft.UI.Xaml.Controls.h>
#include <winrt/Microsoft.UI.Xaml.Hosting.h>
#include <winrt/Microsoft.UI.Xaml.Markup.h>
#include <winrt/Microsoft.UI.Xaml.Media.h>
#include <winrt/Microsoft.UI.Xaml.Media.Imaging.h>
#include <winrt/Microsoft.UI.Xaml.Shapes.h>
#include <winrt/Microsoft.UI.Xaml.XamlTypeInfo.h>

namespace fs = std::filesystem;
namespace mux = winrt::Microsoft::UI::Xaml;
namespace muxc = winrt::Microsoft::UI::Xaml::Controls;
namespace muxm = winrt::Microsoft::UI::Xaml::Media;

struct Options
{
    std::wstring scene;
    fs::path out;
    fs::path assets;
    fs::path makeImages;
    int imageCount = -1;
    bool sharedImage = false;
    bool fullDecode = false;
    int extraText = 0;
    int bigCollection = 0;
    int storedImages = 0;
    bool withCalibration = false;
    int settleMs = 3000;
    bool remove = false;
    bool failPost = false;
};

Options g_options;
bool g_stable = false;
int g_stabilityMs = 0;

size_t PrivateWorkingSet()
{
    PROCESS_MEMORY_COUNTERS_EX2 counters{ sizeof(counters) };
    winrt::check_bool(K32GetProcessMemoryInfo(GetCurrentProcess(),
        reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters), sizeof(counters)));
    return counters.PrivateWorkingSetSize;
}

std::string JsonString(std::wstring_view text)
{
    std::string result = "\"";
    for (char c : winrt::to_string(text))
    {
        if (c == '"' || c == '\\') { result += '\\'; result += c; }
        else if (static_cast<unsigned char>(c) < 0x20) { result += std::format("\\u{:04x}", static_cast<int>(c)); }
        else { result += c; }
    }
    return result + "\"";
}

std::wstring EventName(std::wstring_view name)
{
    return std::format(L"Local\\WinUIMemBreakdown_{}_{}", GetCurrentProcessId(), name);
}

HANDLE NamedEvent(std::wstring_view name)
{
    HANDLE handle = CreateEventW(nullptr, TRUE, FALSE, EventName(name).c_str());
    winrt::check_bool(handle != nullptr);
    return handle;
}

void WriteText(fs::path const& path, std::string const& text)
{
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file << text;
    file.close();
    if (!file) { throw std::runtime_error("could not write " + path.string()); }
}

// Handles stay open so a tool that starts waiting late still sees the event.
void Signal(std::wstring_view phase, std::wstring_view detail = {})
{
    static std::map<std::wstring, HANDLE, std::less<>> events;
    LARGE_INTEGER qpc;
    QueryPerformanceCounter(&qpc);
    WriteText(g_options.out / (std::wstring(phase) + L".json"), std::format(
        "{{\"pid\":{},\"scene\":{},\"phase\":{},\"qpc\":{},\"settleMs\":{},\"imageCount\":{},"
        "\"sharedImage\":{},\"fullDecode\":{},\"extraText\":{},\"withCalibration\":{},\"stable\":{},\"stabilityMs\":{},\"detail\":{}}}\n",
        GetCurrentProcessId(), JsonString(g_options.scene), JsonString(phase), qpc.QuadPart,
        g_options.settleMs, g_options.imageCount, g_options.sharedImage, g_options.fullDecode,
        g_options.extraText, g_options.withCalibration, g_stable, g_stabilityMs, JsonString(detail)));
    auto [it, added] = events.try_emplace(std::wstring(phase), nullptr);
    if (added) { it->second = NamedEvent(phase); }
    winrt::check_bool(SetEvent(it->second));
}

// ---------------------------------------------------------------- calibration

constexpr size_t KB = 1024;
constexpr size_t MB = 1024 * KB;

class Calibration
{
public:
    void Allocate()
    {
        ProcessHeap();
        PrivateHeap();
        Stack();
        Section();
        Virtual();
        Textures();
        std::string text = "{\"pid\":" + std::to_string(GetCurrentProcessId()) + ",\"items\":[\n";
        for (size_t i = 0; i < m_items.size(); ++i)
        {
            text += m_items[i] + (i + 1 < m_items.size() ? ",\n" : "\n");
        }
        WriteText(g_options.out / L"calibration-expected.json", text + "]}\n");
    }

private:
    static void Touch(void* data, size_t size)
    {
        // Non-zero, position-dependent content, so pages cannot be combined or stay demand-zero.
        auto words = static_cast<uint64_t*>(data);
        for (size_t i = 0; i < size / sizeof(uint64_t); ++i)
        {
            words[i] = (reinterpret_cast<uintptr_t>(words + i) * 0x9E3779B97F4A7C15ull) | 1;
        }
    }

    void Add(char const* name, char const* kind, void const* address, size_t count, size_t each,
        size_t touched, char const* note)
    {
        m_items.push_back(std::format(
            "{{\"name\":\"{}\",\"kind\":\"{}\",\"address\":\"0x{:x}\",\"count\":{},\"bytesEach\":{},"
            "\"totalBytes\":{},\"touchedBytes\":{},\"note\":\"{}\"}}",
            name, kind, reinterpret_cast<uintptr_t>(address), count, each, count * each, touched, note));
    }

    void ProcessHeap()
    {
        constexpr size_t count = 10000, each = 256;
        for (size_t i = 0; i < count; ++i)
        {
            void* block = HeapAlloc(GetProcessHeap(), 0, each);
            winrt::check_pointer(block);
            Touch(block, each);
            m_blocks.push_back(block);
        }
        Add("process-heap-small", "heap", GetProcessHeap(), count, each, count * each,
            "address is the heap handle; sizes are requested bytes, without heap overhead");
    }

    void PrivateHeap()
    {
        constexpr size_t count = 512, each = 16 * KB;
        HANDLE heap = HeapCreate(0, 0, 0);
        winrt::check_bool(heap != nullptr);
        for (size_t i = 0; i < count; ++i)
        {
            void* block = HeapAlloc(heap, 0, each);
            winrt::check_pointer(block);
            Touch(block, each);
            m_blocks.push_back(block);
        }
        Add("private-heap-16k", "heap", heap, count, each, count * each,
            "address is the heap handle; sizes are requested bytes, without heap overhead");
    }

    struct StackInfo
    {
        HANDLE ready;
        void* address;
    };

    static constexpr size_t StackBytes = 512 * KB;

    static DWORD WINAPI StackThread(void* parameter)
    {
        auto info = static_cast<StackInfo*>(parameter);
        void* data = _alloca(StackBytes);
        Touch(data, StackBytes);
        info->address = data;
        SetEvent(info->ready);
        Sleep(INFINITE);
        return 0;
    }

    void Stack()
    {
        StackInfo info{ CreateEventW(nullptr, TRUE, FALSE, nullptr), nullptr };
        winrt::check_bool(info.ready != nullptr);
        HANDLE thread = CreateThread(nullptr, 2 * MB, StackThread, &info, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
        winrt::check_bool(thread != nullptr);
        winrt::check_bool(WaitForSingleObject(info.ready, INFINITE) == WAIT_OBJECT_0);
        CloseHandle(info.ready);
        CloseHandle(thread);
        Add("thread-stack", "stack", info.address, 1, StackBytes, StackBytes,
            "the thread also has a few pages of normal stack use; 2 MB is reserved");
    }

    void Section()
    {
        constexpr size_t size = 8 * MB;
        HANDLE mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, size, nullptr);
        winrt::check_bool(mapping != nullptr);
        void* view = MapViewOfFile(mapping, FILE_MAP_WRITE, 0, 0, size);
        winrt::check_pointer(view);
        Touch(view, size);
        Add("pagefile-section", "section", view, 1, size, size,
            "shareable memory: expected in the total working set, not in private bytes");
    }

    void Virtual()
    {
        void* touched = VirtualAlloc(nullptr, 16 * MB, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        winrt::check_pointer(touched);
        Touch(touched, 16 * MB);
        Add("virtual-touched", "virtualalloc", touched, 1, 16 * MB, 16 * MB, "committed and resident");

        void* untouched = VirtualAlloc(nullptr, 16 * MB, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        winrt::check_pointer(untouched);
        Add("virtual-untouched", "virtualalloc", untouched, 1, 16 * MB, 0, "committed, not resident");

        void* reserved = VirtualAlloc(nullptr, 32 * MB, MEM_RESERVE, PAGE_NOACCESS);
        winrt::check_pointer(reserved);
        Add("virtual-reserved", "virtualalloc", reserved, 1, 32 * MB, 0, "reserved only");
    }

    void Textures()
    {
        HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
            nullptr, 0, D3D11_SDK_VERSION, m_device.put(), nullptr, m_context.put());
        bool const fallback = FAILED(hr);
        if (fallback)
        {
            winrt::check_hresult(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                nullptr, 0, D3D11_SDK_VERSION, m_device.put(), nullptr, m_context.put()));
        }
        winrt::com_ptr<IDXGIAdapter> adapter;
        winrt::check_hresult(m_device.as<IDXGIDevice>()->GetAdapter(adapter.put()));
        DXGI_ADAPTER_DESC adapterDesc{};
        winrt::check_hresult(adapter->GetDesc(&adapterDesc));
        m_items.push_back(std::format(
            "{{\"name\":\"d3d-device\",\"kind\":\"info\",\"adapter\":{},\"vendorId\":{},\"warpFallback\":{},"
            "\"note\":\"with a software adapter, texture memory is in this process\"}}",
            JsonString(adapterDesc.Description), adapterDesc.VendorId, fallback));

        Texture("texture-default-2048", 2048, D3D11_USAGE_DEFAULT, D3D11_BIND_SHADER_RESOURCE, 0);
        Texture("texture-staging-1024", 1024, D3D11_USAGE_STAGING, 0, D3D11_CPU_ACCESS_READ | D3D11_CPU_ACCESS_WRITE);
        m_context->Flush();
    }

    void Texture(char const* name, UINT side, D3D11_USAGE usage, UINT bind, UINT access)
    {
        size_t const size = static_cast<size_t>(side) * side * 4;
        std::vector<uint64_t> pixels(size / sizeof(uint64_t));
        Touch(pixels.data(), size);
        D3D11_TEXTURE2D_DESC desc{ side, side, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, { 1, 0 }, usage, bind, access, 0 };
        D3D11_SUBRESOURCE_DATA data{ pixels.data(), side * 4, 0 };
        winrt::com_ptr<ID3D11Texture2D> texture;
        winrt::check_hresult(m_device->CreateTexture2D(&desc, &data, texture.put()));
        Add(name, "texture", texture.get(), 1, size, size,
            "address is the COM object; bytes are width x height x 4, the driver may add padding");
        m_textures.push_back(texture);
    }

    std::vector<void*> m_blocks;
    std::vector<std::string> m_items;
    std::vector<winrt::com_ptr<ID3D11Texture2D>> m_textures;
    winrt::com_ptr<ID3D11Device> m_device;
    winrt::com_ptr<ID3D11DeviceContext> m_context;
};

// Lives for the whole process so nothing is released before a capture.
Calibration& TheCalibration()
{
    static Calibration* instance = new Calibration();
    return *instance;
}

// --------------------------------------------------------------------- images

constexpr int ImageWidth = 1920;
constexpr int ImageHeight = 1080;

fs::path ImagePath(fs::path const& folder, int index)
{
    return folder / std::format(L"image{:02}.bmp", index);
}

void MakeImages(fs::path const& folder, int count)
{
    fs::create_directories(folder);
    constexpr DWORD stride = ImageWidth * 3;
    static_assert(stride % 4 == 0);
    std::vector<uint8_t> pixels(static_cast<size_t>(stride) * ImageHeight);
    for (int index = 0; index < count; ++index)
    {
        for (int y = 0; y < ImageHeight; ++y)
        {
            for (int x = 0; x < ImageWidth; ++x)
            {
                uint8_t* pixel = &pixels[static_cast<size_t>(y) * stride + static_cast<size_t>(x) * 3];
                pixel[0] = static_cast<uint8_t>(x + index * 40);
                pixel[1] = static_cast<uint8_t>(y + index * 80);
                pixel[2] = static_cast<uint8_t>((x ^ y) + index * 20);
            }
        }
        BITMAPINFOHEADER info{ sizeof(info), ImageWidth, ImageHeight, 1, 24, BI_RGB, static_cast<DWORD>(pixels.size()) };
        BITMAPFILEHEADER header{};
        header.bfType = 0x4D42;
        header.bfOffBits = sizeof(header) + sizeof(info);
        header.bfSize = header.bfOffBits + static_cast<DWORD>(pixels.size());
        std::ofstream file(ImagePath(folder, index), std::ios::binary | std::ios::trunc);
        file.write(reinterpret_cast<char const*>(&header), sizeof(header));
        file.write(reinterpret_cast<char const*>(&info), sizeof(info));
        file.write(reinterpret_cast<char const*>(pixels.data()), pixels.size());
        file.close();
        if (!file) { throw std::runtime_error("could not write test image"); }
    }
}

// --------------------------------------------------------------------- scenes

// A scene returns its content and calls addPending/donePending around asynchronous loads.
struct SceneContext
{
    std::function<void()> addPending;
    std::function<void()> donePending;
    std::function<void(std::wstring)> fail;
};

using SceneFactory = mux::UIElement(*)(SceneContext const&);

void AddImages(muxc::Panel const& panel, SceneContext const& context)
{
    muxm::Imaging::BitmapImage shared{ nullptr };
    for (int i = 0; i < g_options.imageCount; ++i)
    {
        muxc::Image image;
        image.Width(320);
        image.Height(180);
        context.addPending();
        image.ImageOpened([done = context.donePending](auto&&, auto&&) { done(); });
        image.ImageFailed([fail = context.fail](auto&&, mux::ExceptionRoutedEventArgs const& e)
        {
            fail(L"image failed: " + std::wstring(e.ErrorMessage()));
        });
        // In the tree before the source is set, so render-size decoding can apply.
        panel.Children().Append(image);

        muxm::Imaging::BitmapImage bitmap = shared;
        if (!bitmap)
        {
            bitmap = muxm::Imaging::BitmapImage();
            if (g_options.fullDecode) { bitmap.DecodePixelWidth(ImageWidth); }
            fs::path const path = fs::absolute(ImagePath(g_options.assets, i));
            bitmap.UriSource(winrt::Windows::Foundation::Uri(L"file:///" + path.generic_wstring()));
            if (g_options.sharedImage) { shared = bitmap; }
        }
        image.Source(bitmap);
    }
}

void AddText(muxc::Panel const& panel, int count, wchar_t const* prefix)
{
    for (int i = 0; i < count; ++i)
    {
        muxc::TextBlock text;
        text.Text(std::format(L"{} {}: The quick brown fox jumps over the lazy dog", prefix, i));
        panel.Children().Append(text);
    }
}

mux::UIElement BlankScene(SceneContext const& context)
{
    static std::vector<muxm::Imaging::BitmapImage> stored;
    for (int i = 0; i < g_options.storedImages; ++i)
    {
        fs::path const path = fs::absolute(ImagePath(g_options.assets, 0));
        muxm::Imaging::BitmapImage bitmap;
        bitmap.UriSource(winrt::Windows::Foundation::Uri(std::format(L"file:///{}?{}", path.generic_wstring(), i)));
        stored.push_back(bitmap);
    }
    if (g_options.storedImages > 0)
    {
        // An image only loads for an element that shows it. Remove the elements once every image has loaded.
        muxc::Canvas canvas;
        auto left = std::make_shared<int>(g_options.storedImages);
        for (auto const& bitmap : stored)
        {
            bitmap.ImageOpened([left, canvas](auto&&...) { if (--*left == 0) { canvas.Children().Clear(); } });
            muxc::Image image;
            image.Width(1);
            image.Height(1);
            image.Source(bitmap);
            canvas.Children().Append(image);
        }
        return canvas;
    }
    if (g_options.imageCount == 0 && g_options.extraText == 0 && g_options.bigCollection == 0) { return nullptr; }
    muxc::StackPanel root;
    if (g_options.bigCollection > 0)
    {
        muxm::LinearGradientBrush brush;
        auto stops = brush.GradientStops();
        for (int i = 0; i < g_options.bigCollection; ++i) { stops.Append(muxm::GradientStop()); }
        if (g_options.bigCollection < 100)
        {
            // Collection kinds the walk must tell apart: a dictionary, points (not objects) and path figures.
            root.Resources().Insert(winrt::box_value(L"Big"), brush);
            mux::Shapes::Polyline line;
            for (int i = 0; i < 50; ++i) { line.Points().Append({ 1.5f + i, 2.5f * i }); }
            root.Children().Append(line);
            muxm::PathGeometry geometry;
            geometry.Figures().Append(muxm::PathFigure());
            mux::Shapes::Path path;
            path.Data(geometry);
            root.Children().Append(path);
        }
        else { root.Tag(brush); }
    }
    AddText(root, g_options.extraText, L"Extra");
    AddImages(root, context);
    return root;
}

mux::UIElement RichScene(SceneContext const& context)
{
    muxc::StackPanel root;
    root.Spacing(6);

    wchar_t const* const fonts[] = { L"Segoe UI Variable", L"Consolas", L"Georgia", L"Segoe UI Emoji" };
    double const sizes[] = { 12, 14, 20, 28 };
    for (auto font : fonts)
    {
        for (double size : sizes)
        {
            muxc::TextBlock text;
            text.FontFamily(muxm::FontFamily(font));
            text.FontSize(size);
            text.Text(L"Memory breakdown sample 0123456789 \x00E9\x00F1\x00FC \x65E5\x672C\x8A9E \xD83D\xDE00");
            root.Children().Append(text);
        }
    }

    muxc::Button button;
    button.Content(winrt::box_value(L"Button"));
    root.Children().Append(button);

    muxc::StackPanel images;
    images.Orientation(muxc::Orientation::Horizontal);
    images.Spacing(6);
    root.Children().Append(images);
    AddImages(images, context);
    AddText(root, g_options.extraText, L"Extra");

    muxc::ScrollViewer viewer;
    viewer.Content(root);
    return viewer;
}

struct SceneEntry
{
    SceneFactory factory;
    int defaultImages;
};

// Add later scenes here.
std::map<std::wstring, SceneEntry> const g_scenes = {
    { L"blank", { BlankScene, 0 } },
    { L"rich", { RichScene, 4 } },
};

// Runs before Application::Start and never returns.
void RunIdleCore()
{
    winrt::init_apartment(winrt::apartment_type::single_threaded);
    auto controller = winrt::Microsoft::UI::Dispatching::DispatcherQueueController::CreateOnCurrentThread();
    auto manager = mux::Hosting::WindowsXamlManager::InitializeForCurrentThread();
    auto pump = [](DWORD ms)
    {
        for (ULONGLONG const end = GetTickCount64() + ms; GetTickCount64() < end; Sleep(5))
        {
            for (MSG message; PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE);) { DispatchMessageW(&message); }
        }
    };
    pump(1000);

    // XAML's private test interface (dxaml\xcp\inc\IXamlTestHooks-win.h), called by vtable slot.
    winrt::hstring const name = L"Microsoft.UI.Xaml.DxamlCoreTestHooks";
    auto const getFactory = reinterpret_cast<HRESULT(WINAPI*)(void*, void**)>(
        GetProcAddress(GetModuleHandleW(L"Microsoft.ui.xaml.dll"), "DllGetActivationFactory"));
    winrt::com_ptr<::IUnknown> factory, statics, instance, hooks;
    winrt::check_hresult(getFactory(winrt::get_abi(name), factory.put_void()));
    winrt::check_hresult(factory->QueryInterface(winrt::guid(L"84118843-ff81-55aa-9153-bca77f03a774"), statics.put_void()));
    auto const slot = [](winrt::com_ptr<::IUnknown> const& object, int index) { return (*reinterpret_cast<void***>(object.get()))[index]; };
    winrt::check_hresult(reinterpret_cast<HRESULT(WINAPI*)(void*, void**)>(slot(statics, 6))(statics.get(), instance.put_void()));
    winrt::check_hresult(instance->QueryInterface(winrt::guid(L"43d4bcbd-4f02-4651-9ecc-dcfec9f786a7"), hooks.put_void()));
    reinterpret_cast<void(WINAPI*)(void*, int, bool, bool*)>(slot(hooks, 24))(hooks.get(), 32 /* EnableCoreShutdown */, true, nullptr);

    HANDLE const goDown = NamedEvent(L"go-down");
    HANDLE const goUp = NamedEvent(L"go-up");
    Signal(L"ready");
    WaitForSingleObject(goDown, INFINITE); // no message pump here, so walks stay queued
    reinterpret_cast<void(WINAPI*)(void*)>(slot(hooks, 68))(hooks.get()); // ResetVisualTree
    winrt::check_hresult(reinterpret_cast<HRESULT(WINAPI*)(void*)>(slot(hooks, 70))(hooks.get())); // ShutdownXaml
    Signal(L"down");
    WaitForSingleObject(goUp, INFINITE);
    winrt::check_hresult(reinterpret_cast<HRESULT(WINAPI*)(void*)>(slot(hooks, 72))(hooks.get())); // InitializeXaml
    Signal(L"up");
    pump(60000);
    ExitProcess(0);
}

// --------------------------------------------------------- failed allocation

// Makes one malloc call in Microsoft.ui.xaml.dll return null, by patching that DLL's import.
struct FailedMalloc
{
    static constexpr size_t Size = 40; // sizeof(DeferredInvoke) in xcpwindow.cpp
    static inline void* (*Original)(size_t) = nullptr;
    static inline DWORD UIThread = 0;
    static inline LONG Armed = 0;
    static inline HANDLE Hit = nullptr;

    static void* Malloc(size_t size)
    {
        if (size == Size && GetCurrentThreadId() != UIThread && InterlockedExchange(&Armed, 0))
        {
            SetEvent(Hit);
            return nullptr;
        }
        return Original(size);
    }

    static void Arm()
    {
        UIThread = GetCurrentThreadId();
        Hit = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        auto const base = reinterpret_cast<uint8_t*>(GetModuleHandleW(L"Microsoft.ui.xaml.dll"));
        auto const nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
        auto import = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(
            base + nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
        for (; import->Name; ++import)
        {
            auto name = reinterpret_cast<IMAGE_THUNK_DATA*>(base + import->OriginalFirstThunk);
            auto slot = reinterpret_cast<IMAGE_THUNK_DATA*>(base + import->FirstThunk);
            for (; name->u1.AddressOfData; ++name, ++slot)
            {
                if (IMAGE_SNAP_BY_ORDINAL(name->u1.Ordinal) ||
                    strcmp(reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + name->u1.AddressOfData)->Name, "malloc") != 0) { continue; }
                DWORD protection;
                winrt::check_bool(VirtualProtect(slot, sizeof(*slot), PAGE_READWRITE, &protection));
                Original = reinterpret_cast<void* (*)(size_t)>(slot->u1.Function);
                slot->u1.Function = reinterpret_cast<ULONGLONG>(&Malloc);
                VirtualProtect(slot, sizeof(*slot), protection, &protection);
                InterlockedExchange(&Armed, 1);
                return;
            }
        }
        throw std::runtime_error("no malloc import");
    }
};

// ------------------------------------------------------------------------ app

struct App : mux::ApplicationT<App, mux::Markup::IXamlMetadataProvider>
{
    void OnLaunched(mux::LaunchActivatedEventArgs const&)
    {
        Resources().MergedDictionaries().Append(muxc::XamlControlsResources());
        m_queue = winrt::Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread();
        m_window = mux::Window();
        m_window.Title(L"WinUI memory breakdown: " + g_options.scene);
        m_window.AppWindow().Resize({ 1280, 800 });

        // The window's own load is one pending item, so settling cannot start before it.
        m_pending = 1;
        SceneContext const context{
            [this] { ++m_pending; },
            [this] { Done(); },
            [this](std::wstring message) { Fail(message); } };
        auto content = g_scenes.at(g_options.scene).factory(context);
        if (content)
        {
            content.as<mux::FrameworkElement>().Loaded([this](auto&&, auto&&) { Done(); });
            m_window.Content(content);
        }
        m_window.Activate();
        Signal(L"launch");
        if (!content) { Done(); }

        m_deadline = m_queue.CreateTimer();
        m_deadline.Interval(std::chrono::seconds(60));
        m_deadline.IsRepeating(false);
        m_deadline.Tick([this](auto&&, auto&&) { Fail(std::format(L"{} loads still pending after 60 s", m_pending)); });
        if (m_pending > 0) { m_deadline.Start(); }
    }

    mux::Markup::IXamlType GetXamlType(winrt::Windows::UI::Xaml::Interop::TypeName const& type) { return m_provider.GetXamlType(type); }
    mux::Markup::IXamlType GetXamlType(winrt::hstring const& name) { return m_provider.GetXamlType(name); }
    winrt::com_array<mux::Markup::XmlnsDefinition> GetXmlnsDefinitions() { return m_provider.GetXmlnsDefinitions(); }

private:
    void Done()
    {
        if (--m_pending != 0 || m_failed) { return; }
        if (m_deadline) { m_deadline.Stop(); }
        if (g_options.withCalibration) { TheCalibration().Allocate(); }
        Settle([this]
        {
            if (g_options.remove) { WaitForNext(); }
            if (g_options.failPost) { WaitForFailedPost(); }
            Signal(L"settled");
        });
    }

    void Fail(std::wstring const& message)
    {
        if (m_failed) { return; }
        m_failed = true;
        Signal(L"failed", message);
        ExitProcess(3);
    }

    void Settle(std::function<void()> action)
    {
        m_settle = m_queue.CreateTimer();
        m_settle.Interval(std::chrono::milliseconds(g_options.settleMs));
        m_settle.IsRepeating(false);
        m_settle.Tick([this, action = std::move(action)](auto&&, auto&&) { WaitForStableMemory(action); });
        m_settle.Start();
    }

    void WaitForStableMemory(std::function<void()> action)
    {
        m_reference = PrivateWorkingSet();
        m_checkStart = m_referenceTime = GetTickCount64();
        m_stability = m_queue.CreateTimer();
        m_stability.Interval(std::chrono::milliseconds(250));
        m_stability.Tick([this, action = std::move(action)](auto&&, auto&&)
        {
            size_t const now = PrivateWorkingSet();
            uint64_t const time = GetTickCount64();
            if ((now > m_reference ? now - m_reference : m_reference - now) > 128 * 1024)
            {
                m_reference = now;
                m_referenceTime = time;
            }
            bool const stable = time - m_referenceTime >= 3000;
            if (!stable && time - m_checkStart < 30000) { return; }
            m_stability.Stop();
            g_stable = stable;
            g_stabilityMs = static_cast<int>(time - m_checkStart);
            action();
        });
        m_stability.Start();
    }

    void WaitForNext()
    {
        m_next = NamedEvent(L"next");
        winrt::check_bool(RegisterWaitForSingleObject(&m_wait, m_next, [](void* self, BOOLEAN)
        {
            auto app = static_cast<App*>(self);
            app->m_queue.TryEnqueue([app]
            {
                app->m_window.Content(nullptr);
                app->Settle([] { Signal(L"idle"); });
            });
        }, this, INFINITE, WT_EXECUTEONLYONCE));
    }

    void WaitForFailedPost()
    {
        FailedMalloc::Arm();
        winrt::check_bool(RegisterWaitForSingleObject(&m_wait, FailedMalloc::Hit, [](void* self, BOOLEAN)
        {
            auto app = static_cast<App*>(self);
            app->m_queue.TryEnqueue([app] { app->ShowDialog(); });
        }, this, INFINITE, WT_EXECUTEONLYONCE));
    }

    // ContentDialog opens its popup in a callback that XAML posts with ExecuteOnUIThread.
    void ShowDialog()
    {
        m_dialog = muxc::ContentDialog();
        m_dialog.XamlRoot(m_window.Content().XamlRoot());
        m_dialog.Title(winrt::box_value(L"Dialog"));
        m_dialog.CloseButtonText(L"Close");
        m_dialog.Opened([this](auto&&, auto&&) { ++m_opened; });
        m_dialog.ShowAsync();
        m_settle = m_queue.CreateTimer();
        m_settle.Interval(std::chrono::seconds(5));
        m_settle.IsRepeating(false);
        m_settle.Tick([this](auto&&, auto&&) { Signal(L"posted", std::format(L"opened {}", m_opened)); });
        m_settle.Start();
    }

    mux::Window m_window{ nullptr };
    muxc::ContentDialog m_dialog{ nullptr };
    int m_opened = 0;
    winrt::Microsoft::UI::Dispatching::DispatcherQueue m_queue{ nullptr };
    winrt::Microsoft::UI::Dispatching::DispatcherQueueTimer m_settle{ nullptr };
    winrt::Microsoft::UI::Dispatching::DispatcherQueueTimer m_deadline{ nullptr };
    mux::XamlTypeInfo::XamlControlsXamlMetaDataProvider m_provider;
    winrt::Microsoft::UI::Dispatching::DispatcherQueueTimer m_stability{ nullptr };
    size_t m_reference = 0;
    uint64_t m_referenceTime = 0;
    uint64_t m_checkStart = 0;
    HANDLE m_next = nullptr;
    HANDLE m_wait = nullptr;
    int m_pending = 0;
    bool m_failed = false;
};

Options Parse(int argc, wchar_t** argv)
{
    Options options;
    for (int i = 1; i < argc; ++i)
    {
        std::wstring_view const name = argv[i];
        auto value = [&]() -> std::wstring
        {
            if (++i >= argc) { throw std::invalid_argument("missing value for " + winrt::to_string(name)); }
            return argv[i];
        };
        auto choice = [&](std::wstring_view off, std::wstring_view on)
        {
            std::wstring const v = value();
            if (v != off && v != on) { throw std::invalid_argument("bad value for " + winrt::to_string(name)); }
            return v == on;
        };
        if (name == L"--scene") { options.scene = value(); }
        else if (name == L"--out") { options.out = value(); }
        else if (name == L"--assets") { options.assets = value(); }
        else if (name == L"--make-images") { options.makeImages = value(); }
        else if (name == L"--image-count") { options.imageCount = std::stoi(value()); }
        else if (name == L"--images") { options.sharedImage = choice(L"distinct", L"shared"); }
        else if (name == L"--decode") { options.fullDecode = choice(L"render", L"full"); }
        else if (name == L"--extra-text") { options.extraText = std::stoi(value()); }
        else if (name == L"--big-collection") { options.bigCollection = std::stoi(value()); }
        else if (name == L"--stored-images") { options.storedImages = std::stoi(value()); }
        else if (name == L"--with-calibration") { options.withCalibration = true; }
        else if (name == L"--settle-ms") { options.settleMs = std::stoi(value()); }
        else if (name == L"--remove") { options.remove = true; }
        else if (name == L"--fail-post") { options.failPost = true; }
        else { throw std::invalid_argument("unknown option " + winrt::to_string(name)); }
    }
    if (!options.makeImages.empty()) { return options; }
    if (options.out.empty()) { throw std::invalid_argument("--out is required"); }
    if (options.scene != L"calibration" && options.scene != L"idle-core")
    {
        auto const scene = g_scenes.find(options.scene);
        if (scene == g_scenes.end()) { throw std::invalid_argument("unknown --scene"); }
        if (options.imageCount < 0) { options.imageCount = scene->second.defaultImages; }
        if (options.imageCount > 0 && options.assets.empty()) { throw std::invalid_argument("--assets is required for images"); }
    }
    return options;
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
    try
    {
        g_options = Parse(__argc, __wargv);
        if (!g_options.makeImages.empty())
        {
            MakeImages(g_options.makeImages, g_options.imageCount < 0 ? 10 : g_options.imageCount);
            return 0;
        }
        fs::create_directories(g_options.out);
        for (auto stale : { L"launch.json", L"settled.json", L"idle.json", L"ready.json", L"down.json", L"up.json", L"posted.json", L"failed.json", L"calibration-expected.json" })
        {
            fs::remove(g_options.out / stale);
        }

        if (g_options.scene == L"calibration")
        {
            Signal(L"launch");
            TheCalibration().Allocate();
            Sleep(g_options.settleMs);
            size_t reference = PrivateWorkingSet();
            uint64_t const start = GetTickCount64();
            uint64_t referenceTime = start;
            uint64_t time = start;
            while (time - referenceTime < 3000 && time - start < 30000)
            {
                Sleep(250);
                time = GetTickCount64();
                size_t const now = PrivateWorkingSet();
                if ((now > reference ? now - reference : reference - now) > 128 * 1024)
                {
                    reference = now;
                    referenceTime = time;
                }
            }
            g_stable = time - referenceTime >= 3000;
            g_stabilityMs = static_cast<int>(time - start);
            Signal(L"settled");
            Sleep(INFINITE);
        }

        if (g_options.scene == L"idle-core") { RunIdleCore(); }

        winrt::init_apartment(winrt::apartment_type::single_threaded);
        mux::Application::Start([](auto&&) { winrt::make<App>(); });
        return 0;
    }
    catch (winrt::hresult_error const& e)
    {
        fwprintf(stderr, L"error 0x%08x: %s\n", static_cast<unsigned>(e.code()), e.message().c_str());
        if (!g_options.out.empty()) { Signal(L"failed", e.message()); }
    }
    catch (std::exception const& e)
    {
        fprintf(stderr, "error: %s\n", e.what());
        if (!g_options.out.empty()) { Signal(L"failed", winrt::to_hstring(e.what())); }
    }
    return 2;
}
