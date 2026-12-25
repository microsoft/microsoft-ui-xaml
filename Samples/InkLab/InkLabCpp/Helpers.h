// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.

#pragma once

// Small helpers shared by the MainWindow*.cpp files.
namespace InkLabHelpers
{
    using namespace winrt;
    using namespace Microsoft::UI::Xaml::Controls;

    inline constexpr auto AllDevices =
        Windows::UI::Core::CoreInputDeviceTypes::Pen |
        Windows::UI::Core::CoreInputDeviceTypes::Mouse |
        Windows::UI::Core::CoreInputDeviceTypes::Touch;

    inline constexpr int32_t RO_E_CLOSED_HR = static_cast<int32_t>(0x80000013);

#ifdef INK_CONTAINER_PARITY
    inline constexpr bool ContainerParity = true;
#else
    inline constexpr bool ContainerParity = false;
#endif
#ifdef INK_STENCIL_PARITY
    inline constexpr bool StencilParity = true;
#else
    inline constexpr bool StencilParity = false;
#endif

    template <typename... Args>
    std::wstring Fmt(wchar_t const* format, Args... args)
    {
        wchar_t buffer[2048]{};
        swprintf_s(buffer, format, args...);
        return buffer;
    }

    // C++/WinRT operator== compares raw interface pointers; compare COM identity instead.
    inline bool Same(Windows::Foundation::IInspectable const& a, Windows::Foundation::IInspectable const& b)
    {
        if (!a || !b)
        {
            return !a && !b;
        }
        return a.as<Windows::Foundation::IUnknown>() == b.as<Windows::Foundation::IUnknown>();
    }

    inline std::wstring ShortClassName(Windows::Foundation::IInspectable const& o)
    {
        if (!o) { return L"null"; }
        std::wstring name{ get_class_name(o) };
        return name.substr(name.find_last_of(L'.') + 1);
    }

    inline wchar_t const* B(bool value) { return value ? L"True" : L"False"; }

    inline bool IsOn(Primitives::ToggleButton const& toggle)
    {
        auto value = toggle.IsChecked();
        return value && value.Value();
    }

    inline std::wstring SelectedText(ComboBox const& box)
    {
        return std::wstring{ unbox_value_or<hstring>(box.SelectedItem(), L"(none)") };
    }

    // Microsoft.UI.Xaml.Automation.Peers.PatternInterface, in enum order.
    inline constexpr wchar_t const* PatternNames[] = {
        L"Invoke", L"Selection", L"Value", L"RangeValue", L"Scroll", L"ScrollItem", L"ExpandCollapse", L"Grid", L"GridItem",
        L"MultipleView", L"Window", L"SelectionItem", L"Dock", L"Table", L"TableItem", L"Toggle", L"Transform", L"Text",
        L"ItemContainer", L"VirtualizedItem", L"Text2", L"TextChild", L"TextRange", L"Annotation", L"Drag", L"DropTarget",
        L"ObjectModel", L"Spreadsheet", L"SpreadsheetItem", L"Styles", L"Transform2", L"SynchronizedInput", L"TextEdit",
        L"CustomNavigation" };

    // Microsoft.UI.Xaml.Automation.Peers.AutomationControlType, in enum order.
    inline constexpr wchar_t const* ControlTypeNames[] = {
        L"Button", L"Calendar", L"CheckBox", L"ComboBox", L"Edit", L"Hyperlink", L"Image", L"ListItem", L"List", L"Menu",
        L"MenuBar", L"MenuItem", L"ProgressBar", L"RadioButton", L"ScrollBar", L"Slider", L"Spinner", L"StatusBar", L"Tab",
        L"TabItem", L"Text", L"ToolBar", L"ToolTip", L"Tree", L"TreeItem", L"Custom", L"Group", L"Thumb", L"DataGrid",
        L"DataItem", L"Document", L"SplitButton", L"Window", L"Pane", L"Header", L"HeaderItem", L"Table", L"TitleBar",
        L"Separator", L"SemanticZoom", L"AppBar", L"FlipView" };

    inline std::wstring ControlTypeName(Microsoft::UI::Xaml::Automation::Peers::AutomationControlType type)
    {
        auto index = static_cast<size_t>(type);
        return index < std::size(ControlTypeNames) ? ControlTypeNames[index] : std::to_wstring(index);
    }

    inline std::wstring ColorText(Windows::UI::Color c) { return Fmt(L"#%02X%02X%02X%02X", c.A, c.R, c.G, c.B); }

    inline wchar_t const* ModeName(InkInputProcessingMode mode)
    {
        switch (mode)
        {
        case InkInputProcessingMode::None: return L"None";
        case InkInputProcessingMode::Inking: return L"Inking";
        case InkInputProcessingMode::Erasing: return L"Erasing";
        default: return L"?";
        }
    }

    inline wchar_t const* ToolName(InkToolbarTool tool)
    {
        switch (tool)
        {
        case InkToolbarTool::BallpointPen: return L"BallpointPen";
        case InkToolbarTool::Pencil: return L"Pencil";
        case InkToolbarTool::Highlighter: return L"Highlighter";
        case InkToolbarTool::Eraser: return L"Eraser";
        case InkToolbarTool::CustomPen: return L"CustomPen";
        case InkToolbarTool::CustomTool: return L"CustomTool";
        default: return L"?";
        }
    }

    inline wchar_t const* InitialControlsName(InkToolbarInitialControls value)
    {
        switch (value)
        {
        case InkToolbarInitialControls::All: return L"All";
        case InkToolbarInitialControls::None: return L"None";
        case InkToolbarInitialControls::PensOnly: return L"PensOnly";
        case InkToolbarInitialControls::AllExceptPens: return L"AllExceptPens";
        default: return L"?";
        }
    }

    inline wchar_t const* PlacementName(InkToolbarButtonFlyoutPlacement value)
    {
        switch (value)
        {
        case InkToolbarButtonFlyoutPlacement::Auto: return L"Auto";
        case InkToolbarButtonFlyoutPlacement::Top: return L"Top";
        case InkToolbarButtonFlyoutPlacement::Bottom: return L"Bottom";
        case InkToolbarButtonFlyoutPlacement::Left: return L"Left";
        case InkToolbarButtonFlyoutPlacement::Right: return L"Right";
        default: return L"?";
        }
    }

    inline wchar_t const* StencilKindName(InkToolbarStencilKind kind)
    {
        return kind == InkToolbarStencilKind::Ruler ? L"Ruler" : kind == InkToolbarStencilKind::Protractor ? L"Protractor" : L"?";
    }

    inline wchar_t const* HighContrastName(InkHighContrastAdjustment value)
    {
        switch (value)
        {
        case InkHighContrastAdjustment::UseSystemColorsWhenNecessary: return L"UseSystemColorsWhenNecessary";
        case InkHighContrastAdjustment::UseSystemColors: return L"UseSystemColors";
        case InkHighContrastAdjustment::UseOriginalColors: return L"UseOriginalColors";
        default: return L"?";
        }
    }

    inline wchar_t const* RightDragName(InkInputRightDragAction value)
    {
        return value == InkInputRightDragAction::LeaveUnprocessed ? L"LeaveUnprocessed" : L"AllowProcessing";
    }

    inline std::wstring DevicesName(Windows::UI::Core::CoreInputDeviceTypes types)
    {
        using Windows::UI::Core::CoreInputDeviceTypes;
        std::wstring s;
        if ((types & CoreInputDeviceTypes::Touch) == CoreInputDeviceTypes::Touch) { s += L"Touch, "; }
        if ((types & CoreInputDeviceTypes::Pen) == CoreInputDeviceTypes::Pen) { s += L"Pen, "; }
        if ((types & CoreInputDeviceTypes::Mouse) == CoreInputDeviceTypes::Mouse) { s += L"Mouse, "; }
        return s.empty() ? L"None" : s.substr(0, s.size() - 2);
    }

    inline wchar_t const* AttributesKindName(Windows::UI::Input::Inking::InkDrawingAttributesKind kind)
    {
        return kind == Windows::UI::Input::Inking::InkDrawingAttributesKind::Pencil ? L"Pencil" : L"Default";
    }

    inline wchar_t const* PenTipName(Windows::UI::Input::Inking::PenTipShape tip)
    {
        return tip == Windows::UI::Input::Inking::PenTipShape::Rectangle ? L"Rectangle" : L"Circle";
    }

    inline std::wstring ExeName()
    {
        wchar_t module[MAX_PATH]{};
        GetModuleFileNameW(nullptr, module, MAX_PATH);
        std::wstring exe{ module };
        exe = exe.substr(exe.find_last_of(L'\\') + 1);
        return exe.substr(0, exe.find_last_of(L'.'));
    }

    inline std::wstring ExeDir()
    {
        wchar_t module[MAX_PATH]{};
        GetModuleFileNameW(nullptr, module, MAX_PATH);
        std::wstring path{ module };
        return path.substr(0, path.find_last_of(L'\\') + 1);
    }

    // %TEMP%\InkLab\, created on demand.
    inline std::wstring TempFolder()
    {
        wchar_t temp[MAX_PATH]{};
        GetTempPathW(MAX_PATH, temp);
        std::wstring folder = std::wstring(temp) + L"InkLab";
        CreateDirectoryW(folder.c_str(), nullptr);
        return folder + L"\\";
    }

    inline bool WriteAllBytes(std::wstring const& file, uint8_t const* data, size_t size)
    {
        FILE* f{};
        bool written = _wfopen_s(&f, file.c_str(), L"wb") == 0 && f && fwrite(data, 1, size, f) == size;
        if (f) { fclose(f); }
        return written;
    }

    inline bool WriteAllText(std::wstring const& file, std::wstring const& text)
    {
        FILE* f{};
        bool written = _wfopen_s(&f, file.c_str(), L"w, ccs=UTF-8") == 0 && f && fputws(text.c_str(), f) >= 0;
        if (f) { fclose(f); }
        return written;
    }
}
