// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "GeneratedTypeSweepTests.h"
#include <XamlTailored.h>
#include <FeatureFlags.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <WindowAutoCloser.h>
#include <collection.h>
#include <wrl.h>
#include <wrl/wrappers/corewrappers.h>
#include <wil/result_macros.h>

#undef GetCurrentTime

#include <Microsoft.UI.Xaml.h>
#include <microsoft.ui.xaml.private.h>

#include "GeneratedTypeSweepTable.h"

#include <atomic>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;
using namespace WEX::Logging;

namespace GeneratedTypeSweepLocal
{
    // Returns the same template for every item: an ItemsControl with an ItemTemplateSelector and no ItemTemplate hands
    // its items panel a container recycling context.
    [wf::Metadata::WebHostHidden]
    public ref class SweepTemplateSelector sealed : public xaml_controls::DataTemplateSelector
    {
    public:
        property xaml::DataTemplate^ ItemTemplate;

        xaml::DataTemplate^ SelectTemplateCore(Platform::Object^ item) override
        {
            return ItemTemplate;
        }

        xaml::DataTemplate^ SelectTemplateCore(Platform::Object^ item, xaml::DependencyObject^ container) override
        {
            return ItemTemplate;
        }
    };
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace ApiSurface {

bool GeneratedTypeSweepTests::ClassSetup()
{
    CommonTestSetupHelper::CommonTestClassSetup();
    return true;
}

bool GeneratedTypeSweepTests::TestSetup()
{
    TestServices::WindowHelper->InitializeXaml();
    return true;
}

bool GeneratedTypeSweepTests::TestCleanup()
{
    TestServices::WindowHelper->ShutdownXaml();
    TestServices::WindowHelper->VerifyTestCleanup();
    return true;
}

namespace
{
    namespace wrl = ::Microsoft::WRL;
    namespace abi_xaml = ::ABI::Microsoft::UI::Xaml;
    using wrl::ComPtr;
    using wrl::Wrappers::HStringReference;

    // An IID no XAML object implements.
    constexpr GUID c_unknownIid = { 0x5b0d3e57, 0x1f4a, 0x4c3e, { 0x9a, 0x61, 0x2d, 0x7c, 0x83, 0x55, 0x0e, 0x19 } };

    // Internal interfaces that some generated classes answer besides their class IID: DirectUI::IXamlPredicate
    // (IXamlPredicate.g.h, conditional XAML namespace predicates) and the internal IVector<T*> of the ParametricCurve,
    // ParametricCurveSegment and PointerKeyFrame collections (dxaml\xcp\dxaml\lib\JoltCollections.h).
    constexpr GUID c_internalInterfaceIids[] =
    {
        { 0x9d571fda, 0xed2c, 0x42c7, { 0x9f, 0x0f, 0xe2, 0x01, 0x18, 0x0f, 0xbb, 0x96 } },
        { 0x852b656f, 0x4e8a, 0x495b, { 0x96, 0xb9, 0x7f, 0xe9, 0xed, 0x5f, 0x29, 0x34 } },
        { 0xbd6681c2, 0x837c, 0x4352, { 0xb5, 0x10, 0x2a, 0xc0, 0x82, 0x28, 0x1e, 0x0a } },
        { 0x23cdcc52, 0x6b38, 0x447a, { 0xb0, 0x6b, 0xfa, 0x51, 0x4f, 0xed, 0xdc, 0x8f } },
    };

    struct TypeRow
    {
        const wchar_t* Name;
        const wchar_t* RuntimeClassName;
        const wchar_t* ClassId;
        bool Activatable;
    };

#define GENERATED_TYPE_SWEEP_ROW(name, runtimeClassName, classId, activatable) { name, runtimeClassName, classId, activatable },
    const TypeRow c_typeRows[] = { GENERATED_TYPE_SWEEP_TYPES(GENERATED_TYPE_SWEEP_ROW) };
#undef GENERATED_TYPE_SWEEP_ROW

    std::wstring ToString(HSTRING value)
    {
        UINT32 length = 0;
        const wchar_t* buffer = ::WindowsGetStringRawBuffer(value, &length);
        return std::wstring(buffer, length);
    }

    std::wstring HResultText(HRESULT hr)
    {
        wchar_t buffer[16] = {};
        swprintf_s(buffer, L"0x%08X", static_cast<unsigned int>(hr));
        return buffer;
    }

    // Runs the IInspectable sweep on objects and records which internal class IIDs were answered, and by what.
    // Every call is made through the object's controlling IUnknown, so a successful QueryInterface (whose result is an
    // opaque pointer for internal class IIDs) is balanced by releasing that same IUnknown.
    class SweepContext
    {
    public:
        SweepContext()
        {
            for (const TypeRow& row : c_typeRows)
            {
                GUID classId = {};
                if (FAILED(::IIDFromString(row.ClassId, &classId)))
                {
                    ++m_failures;
                    LOG_OUTPUT(L"%s: invalid class IID %s", row.Name, row.ClassId);
                }
                m_classIds.push_back(classId);
            }
            m_firstSource.resize(m_classIds.size());
        }

        // Must be called on the UI thread before the first Inspect.
        void Initialize()
        {
            ComPtr<abi_xaml::Automation::IAutomationPropertiesStatics> automationProperties;
            VERIFY_SUCCEEDED(::Windows::Foundation::GetActivationFactory(
                HStringReference(RuntimeClass_Microsoft_UI_Xaml_Automation_AutomationProperties).Get(), &automationProperties));
            VERIFY_SUCCEEDED(automationProperties->get_ItemStatusProperty(&m_itemStatusProperty));
        }

        void Release()
        {
            m_itemStatusProperty.Reset();
        }

        // Returns true when the object was inspected (false for null or an already inspected concrete class).
        bool Inspect(_In_opt_ IInspectable* object, const std::wstring& source, bool dedupe = true)
        {
            if (object == nullptr)
            {
                return false;
            }

            ComPtr<IUnknown> identity;
            if (FAILED(object->QueryInterface(IID_PPV_ARGS(&identity))))
            {
                ++m_failures;
                LOG_OUTPUT(L"%s: QueryInterface(IUnknown) failed", source.c_str());
                return false;
            }

            std::wstring className;
            HSTRING name = nullptr;
            if (SUCCEEDED(object->GetRuntimeClassName(&name)))
            {
                className = ToString(name);
                ::WindowsDeleteString(name);
            }

            // The first pointer of the controlling IUnknown is its vtable, which identifies the concrete class.
            void* const vtable = *reinterpret_cast<void**>(identity.Get());
            if (dedupe && !m_seen.insert(std::make_pair(vtable, className)).second)
            {
                return false;
            }
            ++m_inspected;

            for (size_t i = 0; i < m_classIds.size(); ++i)
            {
                void* result = nullptr;
                if (SUCCEEDED(identity->QueryInterface(m_classIds[i], &result)) && result != nullptr)
                {
                    identity->Release();
                    if (m_firstSource[i].empty())
                    {
                        m_firstSource[i] = source + L" [" + className + L"]";
                    }
                }
            }

            // The Microsoft.UI.Xaml.Controls*.dll binaries are built with C++/WinRT 2.0.230706.1, whose GetIids for a type that
            // composes a XAML class (TextCommandBarFlyout composes FlyoutBase) returns a pointer past the type's own IIDs into
            // its CoTaskMemAlloc block (NonDelegatingGetIids assigns the result of std::copy back to *array; fixed in
            // 2.0.250303.1). Reading that array overruns the block and freeing it corrupts the heap (the test host ends with
            // 0xC0000374 on Windows 11 25H2 x86). Their objects are not asked for their IIDs; restore the call once those
            // binaries move to a fixed C++/WinRT.
            if (!IsBuiltWithFaultyGetIids(vtable))
            {
                QueryReportedIids(object, identity.Get(), source);
            }
            else
            {
                LOG_OUTPUT(L"%s [%s]: GetIids not asked (Microsoft.UI.Xaml.Controls C++/WinRT GetIids defect)", source.c_str(), className.c_str());
            }

            for (const GUID& iid : c_internalInterfaceIids)
            {
                void* result = nullptr;
                if (SUCCEEDED(identity->QueryInterface(iid, &result)) && result != nullptr)
                {
                    identity->Release();
                }
            }

            void* unknownResult = nullptr;
            if (SUCCEEDED(identity->QueryInterface(c_unknownIid, &unknownResult)))
            {
                identity->Release();
                ++m_failures;
                LOG_OUTPUT(L"%s: an unknown IID was answered", source.c_str());
            }

            ComPtr<abi_xaml::IDependencyObject> dependencyObject;
            if (m_itemStatusProperty && SUCCEEDED(identity.As(&dependencyObject)))
            {
                ComPtr<IInspectable> value;
                // Some framework objects (DebugSettings, an automation peer's provider) reject the read with E_UNEXPECTED;
                // the result is recorded, not required.
                const HRESULT hr = dependencyObject->GetValue(m_itemStatusProperty.Get(), &value);
                if (FAILED(hr))
                {
                    LOG_OUTPUT(L"%s: GetValue(AutomationProperties.ItemStatus) returned %s", source.c_str(), HResultText(hr).c_str());
                    // The class lookup of XamlBindingHelper.ConvertValue asks the object for its type index without the
                    // property system's checks; its result is not needed.
                    try
                    {
                        wxaml_interop::TypeName stringType = { L"String", wxaml_interop::TypeKind::Primitive };
                        xaml_markup::XamlBindingHelper::ConvertValue(stringType, reinterpret_cast<Platform::Object^>(object));
                    }
                    catch (Platform::Exception^ e)
                    {
                        LOG_OUTPUT(L"%s: XamlBindingHelper.ConvertValue threw %s", source.c_str(), HResultText(e->HResult).c_str());
                    }
                }
            }
            return true;
        }

        // Asks the non-delegating inner object of a composed object for its IIDs and runtime class name.
        void InspectInner(_In_ IInspectable* inner, const std::wstring& source)
        {
            ULONG count = 0;
            IID* iids = nullptr;
            if (SUCCEEDED(inner->GetIids(&count, &iids)))
            {
                ::CoTaskMemFree(iids);
            }
            else
            {
                ++m_failures;
                LOG_OUTPUT(L"%s: inner GetIids failed", source.c_str());
            }

            HSTRING name = nullptr;
            if (SUCCEEDED(inner->GetRuntimeClassName(&name)))
            {
                ::WindowsDeleteString(name);
            }
            else
            {
                ++m_failures;
                LOG_OUTPUT(L"%s: inner GetRuntimeClassName failed", source.c_str());
            }
        }

        // Logs one line per table row reached in this method.
        void Report(const wchar_t* method)
        {
            size_t reached = 0;
            for (size_t i = 0; i < m_firstSource.size(); ++i)
            {
                if (!m_firstSource[i].empty())
                {
                    ++reached;
                    LOG_OUTPUT(L"%s: %s answered by %s", method, c_typeRows[i].Name, m_firstSource[i].c_str());
                }
            }

            LOG_OUTPUT(L"%s: inspected %u objects; %u of %u internal class IIDs answered; %u failures",
                method, static_cast<unsigned int>(m_inspected), static_cast<unsigned int>(reached),
                static_cast<unsigned int>(m_firstSource.size()), static_cast<unsigned int>(m_failures));
        }

        size_t Inspected() const { return m_inspected; }
        size_t Failures() const { return m_failures; }

    private:
        // Whether the object whose vtable this is lives in one of the Microsoft.UI.Xaml.Controls*.dll binaries.
        bool IsBuiltWithFaultyGetIids(const void* vtable)
        {
            HMODULE module = nullptr;
            if (!::GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                    static_cast<LPCWSTR>(vtable), &module))
            {
                return false;
            }
            const auto known = m_faultyGetIidsModules.find(module);
            if (known != m_faultyGetIidsModules.end())
            {
                return known->second;
            }

            wchar_t path[MAX_PATH] = {};
            const DWORD length = ::GetModuleFileNameW(module, path, ARRAYSIZE(path));
            const wchar_t* name = wcsrchr(path, L'\\');
            name = (name != nullptr) ? name + 1 : path;
            constexpr wchar_t c_controlsPrefix[] = L"Microsoft.UI.Xaml.Controls";
            const bool faulty = length != 0 && _wcsnicmp(name, c_controlsPrefix, ARRAYSIZE(c_controlsPrefix) - 1) == 0;
            m_faultyGetIidsModules.emplace(module, faulty);
            return faulty;
        }

        void QueryReportedIids(_In_ IInspectable* object, _In_ IUnknown* identity, const std::wstring& source)
        {
            ULONG count = 0;
            IID* iids = nullptr;
            if (FAILED(object->GetIids(&count, &iids)))
            {
                ++m_failures;
                LOG_OUTPUT(L"%s: GetIids failed", source.c_str());
                return;
            }
            for (ULONG i = 0; i < count; ++i)
            {
                ComPtr<IUnknown> reported;
                std::ignore = identity->QueryInterface(iids[i], reinterpret_cast<void**>(reported.GetAddressOf()));
            }
            ::CoTaskMemFree(iids);
        }

        std::vector<GUID> m_classIds;
        std::vector<std::wstring> m_firstSource;
        std::set<std::pair<void*, std::wstring>> m_seen;
        ComPtr<abi_xaml::IDependencyProperty> m_itemStatusProperty;
        std::map<HMODULE, bool> m_faultyGetIidsModules;
        size_t m_inspected = 0;
        size_t m_failures = 0;
    };

    // An app object that composes a XAML class (the XAML object is its non-delegating inner object).
    class SweepOuter : public wrl::RuntimeClass<wrl::RuntimeClassFlags<wrl::WinRtClassicComMix>, IInspectable, wrl::ComposableBase<IInspectable>>
    {
        InspectableClass(L"GeneratedTypeSweepOuter", BaseTrust);

    public:
        using Creator = std::function<HRESULT(IInspectable* outer, IInspectable** inner, IInspectable** instance)>;

        _Check_return_ HRESULT RuntimeClassInitialize(const Creator& create)
        {
            ComPtr<IInspectable> inner;
            ComPtr<IInspectable> instance;
            RETURN_IF_FAILED(create(static_cast<IInspectable*>(this), &inner, &instance));
            RETURN_IF_NULL_ALLOC(inner.Get());
            RETURN_IF_FAILED(SetComposableBasePointers(inner.Get()));
            m_innerNoRef = inner.Get();
            return S_OK;
        }

        IInspectable* InnerNoRef() const { return m_innerNoRef; }

    private:
        IInspectable* m_innerNoRef = nullptr;
    };

    // Internal DXaml interfaces that ItemsControl implements, declared with the vtable order of their generated
    // headers (dxaml\xcp\dxaml\lib\winrtgeneratedclasses\IGroupHeaderMapping.g.h, IContainerRecyclingContext.g.h).
    struct __declspec(uuid("785ff7cd-7787-45bd-bc64-5fa4b48d619e")) __declspec(novtable) ISweepGroupHeaderMapping : public IInspectable
    {
        virtual HRESULT STDMETHODCALLTYPE GroupFromHeader(abi_xaml::IDependencyObject* header, IInspectable** group) = 0;
        virtual HRESULT STDMETHODCALLTYPE HeaderFromGroup(IInspectable* group, abi_xaml::IDependencyObject** header) = 0;
        virtual HRESULT STDMETHODCALLTYPE IndexFromHeader(abi_xaml::IDependencyObject* header, BOOLEAN excludeHiddenEmptyGroups, INT* index) = 0;
        virtual HRESULT STDMETHODCALLTYPE HeaderFromIndex(INT index, abi_xaml::IDependencyObject** header) = 0;
        virtual HRESULT STDMETHODCALLTYPE GroupHeaderContainerFromItemContainer(abi_xaml::IDependencyObject* itemContainer, abi_xaml::IDependencyObject** header) = 0;
    };

    struct __declspec(uuid("2c7129ba-4044-40ed-bdbd-41513f58039c")) __declspec(novtable) ISweepContainerRecyclingContext : public IInspectable
    {
        virtual HRESULT STDMETHODCALLTYPE get_SelectedContainer(abi_xaml::IUIElement** value) = 0;
        virtual HRESULT STDMETHODCALLTYPE put_SelectedContainer(abi_xaml::IUIElement* value) = 0;
        virtual HRESULT STDMETHODCALLTYPE PrepareForItemRecycling(IInspectable* item) = 0;
        virtual HRESULT STDMETHODCALLTYPE IsCompatible(abi_xaml::IUIElement* candidate, BOOLEAN* compatible) = 0;
        virtual HRESULT STDMETHODCALLTYPE ConfigureSelectedContainer(abi_xaml::IUIElement* container) = 0;
        virtual HRESULT STDMETHODCALLTYPE StopRecycling() = 0;
    };

    template <typename TInterface>
    HRESULT GetFactory(const wchar_t* runtimeClassName, ComPtr<TInterface>& factory)
    {
        return ::Windows::Foundation::GetActivationFactory(HStringReference(runtimeClassName).Get(), &factory);
    }

    HRESULT Activate(const wchar_t* runtimeClassName, ComPtr<IInspectable>& instance)
    {
        ComPtr<IActivationFactory> factory;
        RETURN_IF_FAILED(GetFactory(runtimeClassName, factory));
        return factory->ActivateInstance(&instance);
    }

    // The step a composition reached: getting the typed activation factory, or the factory's create method.
    enum class CompositionStage { Factory, Create };

    template <typename TFactory, typename TInstance>
    HRESULT ComposePlain(
        const wchar_t* runtimeClassName,
        HRESULT (STDMETHODCALLTYPE TFactory::*create)(IInspectable*, IInspectable**, TInstance**),
        IInspectable* outer, IInspectable** inner, IInspectable** instance, CompositionStage& stage)
    {
        stage = CompositionStage::Factory;
        ComPtr<TFactory> factory;
        RETURN_IF_FAILED(GetFactory(runtimeClassName, factory));
        stage = CompositionStage::Create;
        ComPtr<TInstance> typed;
        RETURN_IF_FAILED((factory.Get()->*create)(outer, inner, &typed));
        *instance = typed.Detach();
        return S_OK;
    }

    template <typename TFactory, typename TOwner, typename TInstance>
    HRESULT ComposeOwned(
        const wchar_t* runtimeClassName,
        HRESULT (STDMETHODCALLTYPE TFactory::*create)(TOwner*, IInspectable*, IInspectable**, TInstance**),
        IInspectable* ownerObject, IInspectable* outer, IInspectable** inner, IInspectable** instance, CompositionStage& stage)
    {
        stage = CompositionStage::Factory;
        ComPtr<TFactory> factory;
        RETURN_IF_FAILED(GetFactory(runtimeClassName, factory));
        ComPtr<TOwner> owner;
        RETURN_IF_FAILED(ownerObject->QueryInterface(IID_PPV_ARGS(&owner)));
        stage = CompositionStage::Create;
        ComPtr<TInstance> typed;
        RETURN_IF_FAILED((factory.Get()->*create)(owner.Get(), outer, inner, &typed));
        *instance = typed.Detach();
        return S_OK;
    }

    template <typename TFactory, typename TParent, typename TInstance>
    HRESULT ComposeItem(
        const wchar_t* runtimeClassName,
        HRESULT (STDMETHODCALLTYPE TFactory::*create)(IInspectable*, TParent*, IInspectable*, IInspectable**, TInstance**),
        IInspectable* item, IInspectable* parentPeer, IInspectable* outer, IInspectable** inner, IInspectable** instance, CompositionStage& stage)
    {
        stage = CompositionStage::Factory;
        ComPtr<TFactory> factory;
        RETURN_IF_FAILED(GetFactory(runtimeClassName, factory));
        ComPtr<TParent> parent;
        RETURN_IF_FAILED(parentPeer->QueryInterface(IID_PPV_ARGS(&parent)));
        stage = CompositionStage::Create;
        ComPtr<TInstance> typed;
        RETURN_IF_FAILED((factory.Get()->*create)(item, parent.Get(), outer, inner, &typed));
        *instance = typed.Detach();
        return S_OK;
    }

    struct Composable
    {
        const wchar_t* RuntimeClassName;
        const wchar_t* Related; // owner element class or parent peer's element class
        enum class Kind { Plain, Owned, Item } Kind;
        std::function<HRESULT(IInspectable* related, IInspectable* outer, IInspectable** inner, IInspectable** instance, CompositionStage& stage)> Create;
    };

    std::vector<Composable> GetComposables()
    {
        std::vector<Composable> composables;
#define GENERATED_TYPE_SWEEP_PLAIN(factory, method, runtimeClassName) \
        composables.push_back({ runtimeClassName, L"", Composable::Kind::Plain, \
            [](IInspectable*, IInspectable* outer, IInspectable** inner, IInspectable** instance, CompositionStage& stage) \
            { return ComposePlain(runtimeClassName, &factory::method, outer, inner, instance, stage); } });
#define GENERATED_TYPE_SWEEP_OWNED(factory, method, runtimeClassName, ownerClassName) \
        composables.push_back({ runtimeClassName, ownerClassName, Composable::Kind::Owned, \
            [](IInspectable* owner, IInspectable* outer, IInspectable** inner, IInspectable** instance, CompositionStage& stage) \
            { return ComposeOwned(runtimeClassName, &factory::method, owner, outer, inner, instance, stage); } });
#define GENERATED_TYPE_SWEEP_ITEM(factory, method, runtimeClassName, parentClassName) \
        composables.push_back({ runtimeClassName, parentClassName, Composable::Kind::Item, \
            [](IInspectable* parent, IInspectable* outer, IInspectable** inner, IInspectable** instance, CompositionStage& stage) \
            { \
                auto item = ::Windows::Foundation::PropertyValue::CreateString(L"GeneratedTypeSweepItem"); \
                return ComposeItem(runtimeClassName, &factory::method, reinterpret_cast<IInspectable*>(item), parent, outer, inner, instance, stage); \
            } });

        GENERATED_TYPE_SWEEP_COMPOSABLES(GENERATED_TYPE_SWEEP_PLAIN)
        GENERATED_TYPE_SWEEP_OWNED_PEERS(GENERATED_TYPE_SWEEP_OWNED)
        GENERATED_TYPE_SWEEP_ITEM_PEERS(GENERATED_TYPE_SWEEP_ITEM)

#undef GENERATED_TYPE_SWEEP_PLAIN
#undef GENERATED_TYPE_SWEEP_OWNED
#undef GENERATED_TYPE_SWEEP_ITEM
        return composables;
    }

    // Runs one scenario action; a failing action is logged and the sweep goes on.
    void Attempt(const wchar_t* name, const std::function<void()>& action)
    {
        try
        {
            action();
        }
        catch (Platform::Exception^ e)
        {
            LOG_OUTPUT(L"%s threw %s (%s)", name, HResultText(e->HResult).c_str(), e->Message ? e->Message->Data() : L"");
        }
    }

    // Classes that are not activated: they create process-level objects, or their default-constructed instances are
    // not detached objects.
    const std::map<std::wstring, std::wstring> c_activationSkips =
    {
        { L"Microsoft.UI.Xaml.Application", L"process singleton; the test host already owns the Application" },
        { L"Microsoft.UI.Xaml.Window", L"creates a top-level desktop window" },
        { L"Microsoft.UI.Xaml.Hosting.DesktopWindowXamlSource", L"creates a XAML island bound to a host window" },
        { L"Microsoft.UI.Xaml.XamlIsland", L"creates a live XAML island" },
    };

    // Activation factories whose inspection terminates the test host (access violation).
    const std::map<std::wstring, const wchar_t*> c_factorySkips =
    {
        { L"Microsoft.UI.Xaml.Hosting.DesktopWindowXamlSource", L"inspecting the factory terminates the test host" },
    };

    // Public classes that are not registered for RoGetActivationFactory but whose DLL activation factory creates an
    // instance of the class itself (the base classes of other public classes).
    const std::set<std::wstring> c_unregisteredActivations =
    {
        L"Microsoft.UI.Xaml.Controls.MenuFlyoutItemBase",
        L"Microsoft.UI.Xaml.Documents.TextHighlighterBase",
        L"Microsoft.UI.Xaml.Media.Animation.ConnectedAnimationConfiguration",
    };

    // Composed classes that terminate the test host (access violation) when composed with an app outer object here.
    const std::map<std::wstring, const wchar_t*> c_compositionSkips =
    {
        { L"Microsoft.UI.Xaml.DispatcherTimer", L"composition terminates the test host" },
        { L"Microsoft.UI.Xaml.Controls.TimePicker", L"releasing the composed object terminates the test host" },
        { L"Microsoft.UI.Xaml.Automation.Peers.MediaPlayerElementAutomationPeer", L"composition over a detached MediaPlayerElement terminates the test host" },
        { L"Microsoft.UI.Xaml.Automation.Peers.MediaTransportControlsAutomationPeer", L"composition over a detached MediaTransportControls terminates the test host" },
        { L"Microsoft.UI.Xaml.Automation.Peers.SplitMenuFlyoutItemAutomationPeer", L"composition over a detached SplitMenuFlyoutItem terminates the test host" },
    };

    struct ExpectedCompositionFailure
    {
        CompositionStage Stage;
        HRESULT Result;
        const wchar_t* Reason;
    };

    // Composed classes the product rejects with an app outer object, with the step and the exact HRESULT. The factories of
    // the abstract bases activate the abstract core type (ActivationAPI::ActivateInstance), which has no instance; apps
    // derive from a concrete subclass instead. Composition of any other class must succeed.
    const std::map<std::wstring, ExpectedCompositionFailure> c_expectedCompositionFailures =
    {
        { L"Microsoft.UI.Xaml.Media.Brush", { CompositionStage::Create, E_FAIL, L"abstract core type" } },
        { L"Microsoft.UI.Xaml.Media.CacheMode", { CompositionStage::Create, E_FAIL, L"abstract core type" } },
        { L"Microsoft.UI.Xaml.Media.GradientBrush", { CompositionStage::Create, E_UNEXPECTED, L"abstract core type" } },
        { L"Microsoft.UI.Xaml.Media.Animation.ColorKeyFrame", { CompositionStage::Create, E_UNEXPECTED, L"abstract core type" } },
        { L"Microsoft.UI.Xaml.Media.Animation.DoubleKeyFrame", { CompositionStage::Create, E_UNEXPECTED, L"abstract core type" } },
        { L"Microsoft.UI.Xaml.Media.Animation.ObjectKeyFrame", { CompositionStage::Create, E_UNEXPECTED, L"abstract core type" } },
        { L"Microsoft.UI.Xaml.Media.Animation.PointKeyFrame", { CompositionStage::Create, E_UNEXPECTED, L"abstract core type" } },
        { L"Microsoft.UI.Xaml.Media.Media3D.Transform3D", { CompositionStage::Create, E_NOINTERFACE, L"abstract core type" } },
        { L"Microsoft.UI.Xaml.Shapes.Shape", { CompositionStage::Create, E_NOINTERFACE, L"abstract core type" } },
#if !WI_IS_FEATURE_PRESENT(Feature_CommandingImprovements)
        { L"Microsoft.UI.Xaml.Controls.CommandingContainer", { CompositionStage::Factory, E_NOINTERFACE, L"Feature_CommandingImprovements is compiled out" } },
#endif
#if !WI_IS_FEATURE_PRESENT(Feature_Xaml2018)
        { L"Microsoft.UI.Xaml.FrameworkElementEx", { CompositionStage::Factory, E_NOINTERFACE, L"Feature_Xaml2018 is compiled out" } },
        { L"Microsoft.UI.Xaml.InteractionBase", { CompositionStage::Factory, E_NOINTERFACE, L"Feature_Xaml2018 is compiled out" } },
        { L"Microsoft.UI.Xaml.PanelEx", { CompositionStage::Factory, E_NOINTERFACE, L"Feature_Xaml2018 is compiled out" } },
#endif
    };

    // Internal markup extension classes: creating one as a markup root element trips a chk assert in the parser.
    const std::set<std::wstring> c_markupSkips =
    {
        L"CustomResource", L"MarkupExtensionBase", L"NullExtension", L"StaticResource", L"TemplateBinding", L"ThemeResource",
    };

    // Internal elements created from markup whose automation peer is swept as well.
    const std::set<std::wstring> c_markupPeerOwners = { L"AppBarLightDismiss", L"ComboBoxLightDismiss", L"FullWindowMediaRoot" };

    // Inspects the objects a XAML object hands out through its properties (collections, template parts' settings,
    // visual state groups, brushes, text pointers, ...). Each getter is isolated: a throwing getter is logged only.
    void SweepRelatedObjects(SweepContext& context, Platform::Object^ object)
    {
        const std::wstring source = L"related object";
        auto inspect = [&](Platform::Object^ value) { context.Inspect(reinterpret_cast<IInspectable*>(value), source); };
        auto guarded = [&](const wchar_t* name, const std::function<void()>& getters)
        {
            try
            {
                getters();
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"related object: %s threw %s", name, HResultText(e->HResult).c_str());
            }
        };

        if (auto panel = dynamic_cast<xaml_controls::Panel^>(object))
        {
            guarded(L"Panel", [&]() { inspect(panel->Children); inspect(panel->ChildrenTransitions); inspect(panel->Background); });
        }
        if (auto grid = dynamic_cast<xaml_controls::Grid^>(object))
        {
            guarded(L"Grid", [&]() { inspect(grid->RowDefinitions); inspect(grid->ColumnDefinitions); });
        }
        if (auto textBlock = dynamic_cast<xaml_controls::TextBlock^>(object))
        {
            guarded(L"TextBlock", [&]() { inspect(textBlock->Inlines); inspect(textBlock->TextHighlighters); inspect(textBlock->ContentStart); inspect(textBlock->ContentEnd); inspect(textBlock->FontFamily); });
        }
        if (auto richTextBlock = dynamic_cast<xaml_controls::RichTextBlock^>(object))
        {
            guarded(L"RichTextBlock", [&]()
            {
                inspect(richTextBlock->Blocks);
                inspect(richTextBlock->TextHighlighters);
                inspect(richTextBlock->ContentStart);
                for (xaml_docs::Block^ block : richTextBlock->Blocks)
                {
                    inspect(block);
                    if (auto paragraph = dynamic_cast<xaml_docs::Paragraph^>(block))
                    {
                        inspect(paragraph->Inlines);
                    }
                }
            });
        }
        if (auto itemsControl = dynamic_cast<xaml_controls::ItemsControl^>(object))
        {
            guarded(L"ItemsControl", [&]() { inspect(itemsControl->Items); inspect(itemsControl->ItemContainerGenerator); inspect(itemsControl->GroupStyle); inspect(itemsControl->ItemContainerTransitions); inspect(itemsControl->ItemsPanelRoot); });
        }
        if (auto hub = dynamic_cast<xaml_controls::Hub^>(object))
        {
            guarded(L"Hub", [&]() { inspect(hub->Sections); inspect(hub->SectionsInView); });
        }
        if (auto element = dynamic_cast<xaml::FrameworkElement^>(object))
        {
            guarded(L"FrameworkElement", [&]()
            {
                inspect(element->Triggers);
                inspect(element->XamlRoot);
                if (auto resources = element->Resources)
                {
                    inspect(resources);
                    inspect(resources->MergedDictionaries);
                    inspect(resources->ThemeDictionaries);
                }
                auto groups = xaml::VisualStateManager::GetVisualStateGroups(element);
                inspect(groups);
                for (xaml::VisualStateGroup^ group : groups)
                {
                    inspect(group);
                    inspect(group->States);
                    inspect(group->Transitions);
                    for (xaml::VisualState^ state : group->States)
                    {
                        inspect(state);
                        inspect(state->StateTriggers);
                        inspect(state->Setters);
                        if (auto storyboard = state->Storyboard)
                        {
                            inspect(storyboard);
                            inspect(storyboard->Children);
                            for (xaml_animation::Timeline^ timeline : storyboard->Children)
                            {
                                inspect(timeline);
                                if (auto keyFrames = dynamic_cast<xaml_animation::ObjectAnimationUsingKeyFrames^>(timeline))
                                {
                                    inspect(keyFrames->KeyFrames);
                                }
                                if (auto keyFrames = dynamic_cast<xaml_animation::DoubleAnimationUsingKeyFrames^>(timeline))
                                {
                                    inspect(keyFrames->KeyFrames);
                                }
                                if (auto keyFrames = dynamic_cast<xaml_animation::ColorAnimationUsingKeyFrames^>(timeline))
                                {
                                    inspect(keyFrames->KeyFrames);
                                }
                            }
                        }
                    }
                    for (xaml::VisualTransition^ transition : group->Transitions)
                    {
                        inspect(transition);
                        inspect(transition->Storyboard);
                    }
                }
            });
        }
        if (auto element = dynamic_cast<xaml::UIElement^>(object))
        {
            guarded(L"UIElement", [&]()
            {
                inspect(element->KeyboardAccelerators);
                inspect(element->Lights);
                inspect(element->PointerCaptures);
                inspect(element->ContextFlyout);
                inspect(element->Transitions);
                inspect(element->RenderTransform);
                inspect(element->Projection);
                inspect(element->CacheMode);
                inspect(element->Shadow);
                inspect(element->TransformToVisual(nullptr));
                inspect(xaml_automation::AutomationProperties::GetAnnotations(element));
                inspect(xaml_automation::AutomationProperties::GetControlledPeers(element));
                inspect(xaml_automation::AutomationProperties::GetDescribedBy(element));
                inspect(xaml_automation::AutomationProperties::GetFlowsTo(element));
            });
        }
        if (auto control = dynamic_cast<xaml_controls::Control^>(object))
        {
            guarded(L"Control", [&]() { inspect(control->Template); inspect(control->FontFamily); inspect(control->Foreground); inspect(control->Background); inspect(control->BorderBrush); });
        }
        if (auto presenter = dynamic_cast<xaml_controls::ContentPresenter^>(object))
        {
            guarded(L"ContentPresenter", [&]() { inspect(presenter->ContentTemplate); });
        }
        if (auto textBox = dynamic_cast<xaml_controls::TextBox^>(object))
        {
            guarded(L"TextBox", [&]() { if (auto scope = textBox->InputScope) { inspect(scope); inspect(scope->Names); } });
        }
        if (auto button = dynamic_cast<xaml_controls::Button^>(object))
        {
            guarded(L"Button", [&]()
            {
                inspect(button->Flyout);
                if (auto menu = dynamic_cast<xaml_controls::MenuFlyout^>(button->Flyout))
                {
                    inspect(menu->Items);
                }
            });
        }
        if (auto shape = dynamic_cast<xaml_shapes::Shape^>(object))
        {
            guarded(L"Shape", [&]() { inspect(shape->Fill); inspect(shape->Stroke); inspect(shape->StrokeDashArray); });
        }
        if (auto path = dynamic_cast<xaml_shapes::Path^>(object))
        {
            guarded(L"Path", [&]() { inspect(path->Data); });
        }
        if (auto polyline = dynamic_cast<xaml_shapes::Polyline^>(object))
        {
            guarded(L"Polyline", [&]() { inspect(polyline->Points); });
        }
        if (auto border = dynamic_cast<xaml_controls::Border^>(object))
        {
            guarded(L"Border", [&]() { inspect(border->Background); inspect(border->BorderBrush); inspect(border->ChildTransitions); });
        }
        if (auto highlighter = dynamic_cast<xaml_docs::TextHighlighter^>(object))
        {
            guarded(L"TextHighlighter", [&]() { inspect(highlighter->Ranges); });
        }
    }

    // Inspects a XAML object and everything an automation client can reach from it.
    class TreeSweeper
    {
    public:
        explicit TreeSweeper(SweepContext& context) : m_context(context) {}

        void SweepElement(xaml::DependencyObject^ element, int depth)
        {
            if (element == nullptr || depth > 200 || m_elements > 20000)
            {
                return;
            }
            ++m_elements;
            const std::wstring source = L"visual tree";
            m_context.Inspect(reinterpret_cast<IInspectable*>(element), source);

            try
            {
                SweepTemplateSettings(element);
                SweepRelatedObjects(m_context, element);
                if (auto uiElement = dynamic_cast<xaml::UIElement^>(element))
                {
                    SweepPeer(xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(uiElement), 0);
                }
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"visual tree: peer or template settings of %s threw %s", element->GetType()->FullName->Data(), HResultText(e->HResult).c_str());
            }

            int count = 0;
            try
            {
                count = xaml_media::VisualTreeHelper::GetChildrenCount(element);
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"visual tree: GetChildrenCount(%s) threw %s", element->GetType()->FullName->Data(), HResultText(e->HResult).c_str());
            }
            for (int i = 0; i < count; ++i)
            {
                SweepElement(xaml_media::VisualTreeHelper::GetChild(element, i), depth + 1);
            }
        }

        void SweepPeer(xaml_automation_peers::AutomationPeer^ peer, int depth)
        {
            if (peer == nullptr || depth > 50 || m_peers > 20000)
            {
                return;
            }
            ComPtr<IUnknown> identity;
            reinterpret_cast<IInspectable*>(peer)->QueryInterface(IID_PPV_ARGS(&identity));
            if (!m_visitedPeers.insert(identity.Get()).second)
            {
                return;
            }
            m_keepAlive.push_back(peer);
            ++m_peers;
            m_context.Inspect(reinterpret_cast<IInspectable*>(peer), L"automation peer");
            try
            {
                m_context.Inspect(reinterpret_cast<IInspectable*>(peer->GetAnnotations()), L"automation peer annotations");
                m_context.Inspect(reinterpret_cast<IInspectable*>(peer->GetControlledPeers()), L"automation peer controlled peers");
                m_context.Inspect(reinterpret_cast<IInspectable*>(peer->GetLabeledBy()), L"automation peer labeled by");
                m_context.Inspect(reinterpret_cast<IInspectable*>(peer->GetParent()), L"automation peer parent");
            }
            catch (Platform::Exception^)
            {
            }

            for (int pattern = 0; pattern <= 40; ++pattern)
            {
                try
                {
                    auto provider = peer->GetPattern(static_cast<xaml_automation_peers::PatternInterface>(pattern));
                    m_context.Inspect(reinterpret_cast<IInspectable*>(provider), L"pattern provider");
                    SweepPatternObjects(peer, provider, depth);
                }
                catch (Platform::Exception^)
                {
                }
            }

            try
            {
                auto children = peer->GetChildren();
                if (children != nullptr)
                {
                    m_context.Inspect(reinterpret_cast<IInspectable*>(children), L"automation peer children");
                    for (unsigned int i = 0; i < children->Size; ++i)
                    {
                        SweepPeer(children->GetAt(i), depth + 1);
                    }
                }
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"automation peer: GetChildren threw %s", HResultText(e->HResult).c_str());
            }
        }

        size_t Elements() const { return m_elements; }
        size_t Peers() const { return m_peers; }

    private:
        // Objects that pattern providers hand out: the document range of a text provider and the header peers (as UIA
        // providers) of a table item.
        void SweepPatternObjects(xaml_automation_peers::AutomationPeer^ peer, Platform::Object^ provider, int depth)
        {
            if (auto text = dynamic_cast<xaml_automation::Provider::ITextProvider^>(provider))
            {
                m_context.Inspect(reinterpret_cast<IInspectable*>(text->DocumentRange), L"text pattern document range");
            }
            if (auto tableItem = dynamic_cast<xaml_automation::Provider::ITableItemProvider^>(provider))
            {
                SweepProviderPeers(peer, tableItem->GetRowHeaderItems(), depth);
                SweepProviderPeers(peer, tableItem->GetColumnHeaderItems(), depth);
            }
        }

        void SweepProviderPeers(xaml_automation_peers::AutomationPeer^ peer, Platform::Array<xaml_automation::Provider::IRawElementProviderSimple^>^ providers, int depth)
        {
            ComPtr<abi_xaml::Automation::Peers::IAutomationPeerProtected> peerProtected;
            if (providers == nullptr || FAILED(reinterpret_cast<IInspectable*>(peer)->QueryInterface(IID_PPV_ARGS(&peerProtected))))
            {
                return;
            }
            for (unsigned int i = 0; i < providers->Length; ++i)
            {
                xaml_automation::Provider::IRawElementProviderSimple^ provider = providers[i];
                ComPtr<abi_xaml::Automation::Provider::IIRawElementProviderSimple> rawProvider;
                ComPtr<abi_xaml::Automation::Peers::IAutomationPeer> providerPeer;
                if (provider != nullptr &&
                    SUCCEEDED(reinterpret_cast<IInspectable*>(provider)->QueryInterface(IID_PPV_ARGS(&rawProvider))) &&
                    SUCCEEDED(peerProtected->PeerFromProvider(rawProvider.Get(), &providerPeer)) && providerPeer)
                {
                    SweepPeer(reinterpret_cast<xaml_automation_peers::AutomationPeer^>(providerPeer.Get()), depth + 1);
                }
            }
        }

        void SweepTemplateSettings(xaml::DependencyObject^ element)
        {
            const std::wstring source = L"template settings";
            if (auto control = dynamic_cast<xaml_controls::AppBarButton^>(element)) { m_context.Inspect(reinterpret_cast<IInspectable*>(control->TemplateSettings), source); }
            if (auto control = dynamic_cast<xaml_controls::AppBarToggleButton^>(element)) { m_context.Inspect(reinterpret_cast<IInspectable*>(control->TemplateSettings), source); }
            if (auto control = dynamic_cast<xaml_controls::CommandBar^>(element)) { m_context.Inspect(reinterpret_cast<IInspectable*>(control->CommandBarTemplateSettings), source); }
            if (auto control = dynamic_cast<xaml_controls::AppBar^>(element)) { m_context.Inspect(reinterpret_cast<IInspectable*>(control->TemplateSettings), source); }
            if (auto control = dynamic_cast<xaml_controls::ComboBox^>(element)) { m_context.Inspect(reinterpret_cast<IInspectable*>(control->TemplateSettings), source); }
            if (auto control = dynamic_cast<xaml_controls::CalendarView^>(element)) { m_context.Inspect(reinterpret_cast<IInspectable*>(control->TemplateSettings), source); }
            if (auto control = dynamic_cast<xaml_controls::GridViewItem^>(element)) { m_context.Inspect(reinterpret_cast<IInspectable*>(control->TemplateSettings), source); }
            if (auto control = dynamic_cast<xaml_controls::ListViewItem^>(element)) { m_context.Inspect(reinterpret_cast<IInspectable*>(control->TemplateSettings), source); }
            if (auto control = dynamic_cast<xaml_controls::MenuFlyoutItem^>(element)) { m_context.Inspect(reinterpret_cast<IInspectable*>(control->TemplateSettings), source); }
            if (auto control = dynamic_cast<xaml_controls::MenuFlyoutPresenter^>(element)) { m_context.Inspect(reinterpret_cast<IInspectable*>(control->TemplateSettings), source); }
            if (auto control = dynamic_cast<xaml_controls::SplitView^>(element)) { m_context.Inspect(reinterpret_cast<IInspectable*>(control->TemplateSettings), source); }
            if (auto control = dynamic_cast<xaml_controls::ToggleSwitch^>(element)) { m_context.Inspect(reinterpret_cast<IInspectable*>(control->TemplateSettings), source); }
            if (auto control = dynamic_cast<xaml_controls::ToolTip^>(element)) { m_context.Inspect(reinterpret_cast<IInspectable*>(control->TemplateSettings), source); }
        }

        SweepContext& m_context;
        std::set<IUnknown*> m_visitedPeers;
        std::vector<xaml_automation_peers::AutomationPeer^> m_keepAlive;
        size_t m_elements = 0;
        size_t m_peers = 0;
    };

    const wchar_t* const c_sceneMarkup = LR"(
<Grid xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
      xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"
      xmlns:primitives="using:Microsoft.UI.Xaml.Controls.Primitives">
  <Grid.RowDefinitions><RowDefinition Height="*"/></Grid.RowDefinitions>
  <Grid.ColumnDefinitions><ColumnDefinition Width="*"/></Grid.ColumnDefinitions>
  <ScrollViewer HorizontalScrollBarVisibility="Auto">
    <StackPanel>
      <CommandBar x:Name="commandBar" IsOpen="False">
        <AppBarButton Label="One" Icon="Add"><AppBarButton.KeyboardAccelerators><KeyboardAccelerator Key="A" Modifiers="Control,Shift"/></AppBarButton.KeyboardAccelerators></AppBarButton>
        <AppBarToggleButton Label="Two" Icon="Remove"><AppBarToggleButton.KeyboardAccelerators><KeyboardAccelerator Key="B" Modifiers="Control,Shift"/></AppBarToggleButton.KeyboardAccelerators></AppBarToggleButton>
        <AppBarSeparator/>
        <AppBarElementContainer><Button Content="Inner"/></AppBarElementContainer>
        <CommandBar.SecondaryCommands>
          <AppBarButton Label="Three"><AppBarButton.KeyboardAccelerators><KeyboardAccelerator Key="C" Modifiers="Control,Shift"/></AppBarButton.KeyboardAccelerators></AppBarButton>
          <AppBarToggleButton Label="Four"><AppBarToggleButton.KeyboardAccelerators><KeyboardAccelerator Key="D" Modifiers="Control,Shift"/></AppBarToggleButton.KeyboardAccelerators></AppBarToggleButton>
        </CommandBar.SecondaryCommands>
      </CommandBar>
      <Button x:Name="menuButton" Content="Button"><Button.Flyout><MenuFlyout><MenuFlyoutItem Text="a"><MenuFlyoutItem.KeyboardAccelerators><KeyboardAccelerator Key="E" Modifiers="Control,Shift"/></MenuFlyoutItem.KeyboardAccelerators></MenuFlyoutItem><SplitMenuFlyoutItem Text="split"><MenuFlyoutItem Text="split child"/></SplitMenuFlyoutItem><ToggleMenuFlyoutItem Text="b"/><MenuFlyoutSubItem Text="c"><MenuFlyoutItem Text="d"/></MenuFlyoutSubItem><MenuFlyoutSeparator/></MenuFlyout></Button.Flyout></Button>
      <Button x:Name="flyoutButton" Content="Flyout"><Button.Flyout><Flyout><TextBlock Text="flyout"/></Flyout></Button.Flyout></Button>
      <Button x:Name="toolTipButton" Content="ToolTip"><ToolTipService.ToolTip><ToolTip Content="tip"/></ToolTipService.ToolTip></Button>
      <primitives:RepeatButton Content="Repeat"/>
      <primitives:ToggleButton Content="Toggle" IsThreeState="True"/>
      <CheckBox Content="Check" IsChecked="True"/>
      <RadioButton Content="Radio"/>
      <HyperlinkButton Content="Link"/>
      <ToggleSwitch Header="Switch"/>
      <Slider Minimum="0" Maximum="10" Value="3"/>
      <TextBox x:Name="textBox" Text="text" Header="Header" PlaceholderText="placeholder" InputScope="Number"/>
      <PasswordBox Password="secret"/>
      <RichEditBox/>
      <AutoSuggestBox x:Name="autoSuggestBox" QueryIcon="Find"/>
      <TextBlock>Some <Bold>bold</Bold> <Italic>italic</Italic> <Underline>under</Underline> <Hyperlink>link</Hyperlink><LineBreak/><Span><Run Text="run"/></Span></TextBlock>
      <RichTextBlock x:Name="richTextBlock" OverflowContentTarget="{Binding ElementName=overflow}" MaxHeight="40">
        <Paragraph>First paragraph with <Hyperlink>a link</Hyperlink> and <InlineUIContainer><Button Content="inline"/></InlineUIContainer></Paragraph>
        <Paragraph>Second paragraph</Paragraph><Paragraph>Third paragraph</Paragraph>
      </RichTextBlock>
      <RichTextBlockOverflow x:Name="overflow"/>
      <ComboBox x:Name="comboBox" SelectedIndex="0" Header="Combo"><x:String>One</x:String><x:String>Two</x:String><ComboBoxItem Content="Three"/></ComboBox>
      <ComboBox IsEditable="True" SelectedIndex="0"><x:String>Edit</x:String></ComboBox>
      <ListBox SelectedIndex="0"><x:String>One</x:String><ListBoxItem Content="Two"/></ListBox>
      <ListBox DisplayMemberPath="Length"><x:String>display member</x:String></ListBox>
      <ListView x:Name="listView" SelectionMode="Multiple" Header="Header" Height="120"><x:String>One</x:String><x:String>Two</x:String><ListViewItem Content="Three"/></ListView>
      <GridView x:Name="gridView" Height="120"><x:String>One</x:String><x:String>Two</x:String><GridViewItem Content="Three"/></GridView>
      <FlipView Height="60"><x:String>One</x:String><FlipViewItem Content="Two"/></FlipView>
      <CalendarView x:Name="calendarView"/>
      <CalendarDatePicker x:Name="calendarDatePicker"/>
      <DatePicker/>
      <TimePicker/>
      <SplitView x:Name="splitView" DisplayMode="Overlay" OpenPaneLength="100" Height="80"><SplitView.Pane><Button Content="pane"/></SplitView.Pane><Button Content="content"/></SplitView>
      <Hub Height="120"><HubSection Header="One"><DataTemplate><TextBlock Text="one"/></DataTemplate></HubSection><HubSection Header="Two"><DataTemplate><TextBlock Text="two"/></DataTemplate></HubSection></Hub>
      <SemanticZoom Height="80"><SemanticZoom.ZoomedInView><ListView><x:String>In</x:String></ListView></SemanticZoom.ZoomedInView><SemanticZoom.ZoomedOutView><GridView><x:String>Out</x:String></GridView></SemanticZoom.ZoomedOutView></SemanticZoom>
      <ItemsControl><x:String>item</x:String></ItemsControl>
      <ListView x:Name="groupedList" Height="120"><ListView.GroupStyle><GroupStyle><GroupStyle.HeaderTemplate><DataTemplate><TextBlock Text="header"/></DataTemplate></GroupStyle.HeaderTemplate></GroupStyle></ListView.GroupStyle></ListView>
      <GridView x:Name="groupedGrid" Height="120"><GridView.GroupStyle><GroupStyle><GroupStyle.HeaderTemplate><DataTemplate><TextBlock Text="header"/></DataTemplate></GroupStyle.HeaderTemplate></GroupStyle></GridView.GroupStyle></GridView>
      <ItemsControl x:Name="groupedItems"><ItemsControl.ItemsPanel><ItemsPanelTemplate><StackPanel/></ItemsPanelTemplate></ItemsControl.ItemsPanel><ItemsControl.GroupStyle><GroupStyle><GroupStyle.HeaderTemplate><DataTemplate><TextBlock Text="header"/></DataTemplate></GroupStyle.HeaderTemplate></GroupStyle></ItemsControl.GroupStyle></ItemsControl>
      <ListView x:Name="viewList" Height="40"/>
      <TextBlock x:Name="highlighted" Text="highlighted"/>
      <Grid AutomationProperties.LandmarkType="Navigation" AutomationProperties.Name="landmark"><Button Content="in landmark"/></Grid>
      <Grid AutomationProperties.Name="named container"><Button Content="in named container"/></Grid>
      <Border Width="40" Height="40"><Border.Projection><PlaneProjection RotationY="30"/></Border.Projection><Border Width="10" Height="10" Background="Green"/></Border>
      <ContentControl Content="content"/>
      <UserControl><TextBlock Text="user control"/></UserControl>
      <Border BorderThickness="1" BorderBrush="Red"><Viewbox Height="20"><TextBlock Text="viewbox"/></Viewbox></Border>
      <Image Height="20"/>
      <Canvas Height="20"><Rectangle Width="10" Height="10" Fill="Blue"/><Ellipse Width="10" Height="10"/><Line X2="10"/><Polyline Points="0,0 5,5"/><Polygon Points="0,0 5,5 0,5"/><Path Data="M 0,0 L 5,5"/></Canvas>
      <VariableSizedWrapGrid Orientation="Horizontal"><Button Content="vswg"/></VariableSizedWrapGrid>
      <RelativePanel><Button Content="relative"/></RelativePanel>
      <MediaPlayerElement AreTransportControlsEnabled="True" Height="60"/>
    </StackPanel>
  </ScrollViewer>
</Grid>)";
}

void GeneratedTypeSweepTests::SweepActivatableGeneratedTypes()
{
    TestCleanupWrapper cleanup;
    SweepContext context;
    size_t activated = 0;
    size_t activationFailures = 0;
    size_t notDefaultActivatable = 0;
    size_t skipped = 0;
    size_t factories = 0;
    size_t factoryFailures = 0;

    RunOnUIThread([&]()
    {
        context.Initialize();

        // Not every class is registered for RoGetActivationFactory (event args, collections): their activation factories
        // are asked from Microsoft.UI.Xaml.dll itself.
        using GetActivationFactoryFunction = HRESULT(WINAPI*)(HSTRING, IActivationFactory**);
        const auto getMuxFactory = reinterpret_cast<GetActivationFactoryFunction>(
            ::GetProcAddress(::GetModuleHandleW(L"Microsoft.UI.Xaml.dll"), "DllGetActivationFactory"));
        if (getMuxFactory == nullptr)
        {
            ++factoryFailures;
            LOG_OUTPUT(L"Microsoft.UI.Xaml.dll!DllGetActivationFactory was not found.");
        }

        for (const TypeRow& row : c_typeRows)
        {
            if (!row.Activatable)
            {
                continue;
            }
            const auto skip = c_activationSkips.find(row.RuntimeClassName);
            if (skip != c_activationSkips.end())
            {
                ++skipped;
                LOG_OUTPUT(L"%s: skipped (%s)", row.RuntimeClassName, skip->second.c_str());
                continue;
            }

            ComPtr<IInspectable> instance;
            HRESULT hr = Activate(row.RuntimeClassName, instance);
            if (hr == REGDB_E_CLASSNOTREG && getMuxFactory != nullptr && c_unregisteredActivations.count(row.RuntimeClassName) != 0)
            {
                ComPtr<IActivationFactory> factory;
                hr = getMuxFactory(HStringReference(row.RuntimeClassName).Get(), &factory);
                if (SUCCEEDED(hr))
                {
                    hr = factory->ActivateInstance(&instance);
                }
                LOG_OUTPUT(L"%s: activated through the DLL's activation factory (%s)", row.RuntimeClassName, HResultText(hr).c_str());
            }
            if (hr == E_NOTIMPL || hr == REGDB_E_CLASSNOTREG)
            {
                // The factory has no default constructor (automation peers need an owner) or the class is not
                // registered for activation (collections and objects that XAML only hands out).
                ++notDefaultActivatable;
                LOG_OUTPUT(L"%s: not default-activatable (%s)", row.RuntimeClassName, HResultText(hr).c_str());
                continue;
            }
            if (FAILED(hr) || !instance)
            {
                ++activationFailures;
                LOG_OUTPUT(L"%s: activation failed with %s", row.RuntimeClassName, HResultText(hr).c_str());
                continue;
            }
            ++activated;
            context.Inspect(instance.Get(), row.RuntimeClassName, false /*dedupe*/);
        }

        // The activation factory of every class the DLL serves (including the static helper classes).
        const wchar_t* const factoryNames[] =
        {
#define GENERATED_TYPE_SWEEP_FACTORY(runtimeClassName) runtimeClassName,
            GENERATED_TYPE_SWEEP_FACTORIES(GENERATED_TYPE_SWEEP_FACTORY)
#undef GENERATED_TYPE_SWEEP_FACTORY
        };
        for (const wchar_t* runtimeClassName : factoryNames)
        {
            if (getMuxFactory == nullptr)
            {
                break;
            }
            const auto factorySkip = c_factorySkips.find(runtimeClassName);
            if (factorySkip != c_factorySkips.end())
            {
                LOG_OUTPUT(L"%s: factory skipped (%s)", runtimeClassName, factorySkip->second);
                continue;
            }
            ComPtr<IActivationFactory> factory;
            const HRESULT hr = getMuxFactory(HStringReference(runtimeClassName).Get(), &factory);
            if (FAILED(hr) || !factory)
            {
                ++factoryFailures;
                LOG_OUTPUT(L"%s: getting the activation factory failed with %s", runtimeClassName, HResultText(hr).c_str());
                continue;
            }
            ++factories;
            LOG_OUTPUT(L"%s: inspecting the activation factory", runtimeClassName);
            context.Inspect(factory.Get(), std::wstring(runtimeClassName) + L" factory", false /*dedupe*/);
        }

        context.Report(L"SweepActivatableGeneratedTypes");
        context.Release();
    });

    LOG_OUTPUT(L"Activated %u classes, skipped %u, %u not default-activatable, %u activation failures.",
        static_cast<unsigned int>(activated), static_cast<unsigned int>(skipped), static_cast<unsigned int>(notDefaultActivatable),
        static_cast<unsigned int>(activationFailures));
    VERIFY_IS_TRUE(activated > 0);
    LOG_OUTPUT(L"Inspected %u activation factories, %u failures.", static_cast<unsigned int>(factories), static_cast<unsigned int>(factoryFailures));
    VERIFY_ARE_EQUAL(0u, static_cast<unsigned int>(activationFailures));
    VERIFY_ARE_EQUAL(0u, static_cast<unsigned int>(factoryFailures));
    VERIFY_ARE_EQUAL(0u, static_cast<unsigned int>(context.Failures()));
}

void GeneratedTypeSweepTests::SweepComposedGeneratedTypes()
{
    TestCleanupWrapper cleanup;
    SweepContext context;
    size_t composed = 0;
    size_t failed = 0;
    size_t rejected = 0;
    size_t skipped = 0;

    RunOnUIThread([&]()
    {
        context.Initialize();
        ComPtr<abi_xaml::Automation::Peers::IFrameworkElementAutomationPeerStatics> peerStatics;
        VERIFY_SUCCEEDED(GetFactory(RuntimeClass_Microsoft_UI_Xaml_Automation_Peers_FrameworkElementAutomationPeer, peerStatics));

        for (const Composable& composable : GetComposables())
        {
            const auto skip = c_compositionSkips.find(composable.RuntimeClassName);
            if (skip != c_compositionSkips.end())
            {
                ++skipped;
                LOG_OUTPUT(L"%s: skipped (%s)", composable.RuntimeClassName, skip->second);
                continue;
            }
            LOG_OUTPUT(L"Composing %s", composable.RuntimeClassName);
            ComPtr<IInspectable> related;
            if (composable.Kind != Composable::Kind::Plain)
            {
                ComPtr<IInspectable> element;
                HRESULT hr = Activate(composable.Related, element);
                if (SUCCEEDED(hr) && composable.Kind == Composable::Kind::Item)
                {
                    ComPtr<abi_xaml::IUIElement> uiElement;
                    ComPtr<abi_xaml::Automation::Peers::IAutomationPeer> parentPeer;
                    hr = element.As(&uiElement);
                    if (SUCCEEDED(hr))
                    {
                        hr = peerStatics->CreatePeerForElement(uiElement.Get(), &parentPeer);
                    }
                    if (SUCCEEDED(hr) && !parentPeer)
                    {
                        hr = E_POINTER;
                    }
                    if (SUCCEEDED(hr))
                    {
                        hr = parentPeer.As(&related);
                    }
                }
                else
                {
                    related = element;
                }
                if (FAILED(hr))
                {
                    ++failed;
                    LOG_OUTPUT(L"%s: creating the related %s failed with %s", composable.RuntimeClassName, composable.Related, HResultText(hr).c_str());
                    continue;
                }
            }

            ComPtr<SweepOuter> outer;
            CompositionStage stage = CompositionStage::Factory;
            const HRESULT hr = wrl::MakeAndInitialize<SweepOuter>(&outer,
                SweepOuter::Creator([&](IInspectable* outerObject, IInspectable** inner, IInspectable** instance)
                {
                    return composable.Create(related.Get(), outerObject, inner, instance, stage);
                }));
            const wchar_t* stageName = (stage == CompositionStage::Factory) ? L"getting the factory" : L"creating the instance";
            if (FAILED(hr) || !outer)
            {
                const auto expected = c_expectedCompositionFailures.find(composable.RuntimeClassName);
                if (expected != c_expectedCompositionFailures.end() && stage == expected->second.Stage && hr == expected->second.Result)
                {
                    ++rejected;
                    LOG_OUTPUT(L"%s: composition rejected as expected while %s with %s (%s)", composable.RuntimeClassName, stageName, HResultText(hr).c_str(), expected->second.Reason);
                    continue;
                }
                ++failed;
                LOG_OUTPUT(L"%s: composition failed while %s with %s", composable.RuntimeClassName, stageName, HResultText(hr).c_str());
                continue;
            }
            ++composed;
            const std::wstring source = std::wstring(composable.RuntimeClassName) + L" (composed)";
            context.Inspect(static_cast<IInspectable*>(outer.Get()), source, false /*dedupe*/);
            context.InspectInner(outer->InnerNoRef(), source);
        }
        context.Report(L"SweepComposedGeneratedTypes");
        context.Release();
    });

    LOG_OUTPUT(L"Composed %u classes, skipped %u, %u rejected as expected, %u failures.", static_cast<unsigned int>(composed), static_cast<unsigned int>(skipped),
        static_cast<unsigned int>(rejected), static_cast<unsigned int>(failed));
    VERIFY_IS_TRUE(composed > 0);
    VERIFY_ARE_EQUAL(static_cast<unsigned int>(c_expectedCompositionFailures.size()), static_cast<unsigned int>(rejected));
    VERIFY_ARE_EQUAL(0u, static_cast<unsigned int>(failed));
    VERIFY_ARE_EQUAL(0u, static_cast<unsigned int>(context.Failures()));
}

void GeneratedTypeSweepTests::SweepVisualTreeAndAutomationPeers()
{
    TestCleanupWrapper cleanup;
    SweepContext context;
    std::unique_ptr<TreeSweeper> sweeper;
    xaml_controls::Grid^ root = nullptr;

    RunOnUIThread([&]()
    {
        context.Initialize();
        sweeper = std::make_unique<TreeSweeper>(context);
        root = safe_cast<xaml_controls::Grid^>(xaml_markup::XamlReader::Load(Platform::StringReference(c_sceneMarkup)));

        // Data sources that make the items controls create their internal collection views and group containers.
        Attempt(L"grouped data sources", [&]()
        {
            auto groups = ref new Platform::Collections::Vector<Platform::Object^>();
            for (int group = 0; group < 2; ++group)
            {
                auto items = ref new Platform::Collections::Vector<Platform::Object^>();
                items->Append(L"a");
                items->Append(L"b");
                groups->Append(items);
            }
            auto groupedSource = ref new xaml_data::CollectionViewSource();
            groupedSource->IsSourceGrouped = true;
            groupedSource->Source = groups;
            context.Inspect(reinterpret_cast<IInspectable*>(groupedSource->View), L"collection view source");
            context.Inspect(reinterpret_cast<IInspectable*>(groupedSource->View->CollectionGroups), L"collection view source");
            for (Platform::Object^ group : groupedSource->View->CollectionGroups)
            {
                context.Inspect(reinterpret_cast<IInspectable*>(group), L"collection view group");
            }
            safe_cast<xaml_controls::ListView^>(root->FindName(L"groupedList"))->ItemsSource = groupedSource->View;
            safe_cast<xaml_controls::GridView^>(root->FindName(L"groupedGrid"))->ItemsSource = groupedSource->View;
            safe_cast<xaml_controls::ItemsControl^>(root->FindName(L"groupedItems"))->ItemsSource = groupedSource->View;
        });
        Attempt(L"vector view data source", [&]()
        {
            auto view = ref new Platform::Collections::Vector<Platform::Object^>();
            view->Append(L"view");
            safe_cast<xaml_controls::ListView^>(root->FindName(L"viewList"))->ItemsSource = view->GetView();
        });
        Attempt(L"text highlighter", [&]()
        {
            auto highlighter = ref new xaml_docs::TextHighlighter();
            xaml_docs::TextRange range = { 0, 3 };
            highlighter->Ranges->Append(range);
            safe_cast<xaml_controls::TextBlock^>(root->FindName(L"highlighted"))->TextHighlighters->Append(highlighter);
        });
        TestServices::WindowHelper->WindowContent = root;
    });
    if (!sweeper || !root)
    {
        RunOnUIThread([&]() { sweeper.reset(); root = nullptr; context.Release(); });
        VERIFY_FAIL(L"The scene could not be set up.");
        return;
    }
    TestServices::WindowHelper->WaitForIdle();

    RunOnUIThread([&]()
    {
        // Each step is logged before it runs, so a step that ends the test host is the last one in the log.
        LOG_OUTPUT(L"Step: the scene's visual tree and automation peers");
        sweeper->SweepElement(root, 0);

        // The ancestors of the content (the island's internal root elements).
        LOG_OUTPUT(L"Step: content ancestors");
        Attempt(L"content ancestors", [&]()
        {
            xaml::DependencyObject^ topmost = nullptr;
            for (auto parent = xaml_media::VisualTreeHelper::GetParent(root); parent != nullptr; parent = xaml_media::VisualTreeHelper::GetParent(parent))
            {
                context.Inspect(reinterpret_cast<IInspectable*>(parent), L"content ancestor");
                topmost = parent;
            }
            // The topmost ancestor's other children are the island's internal layers (popups, transitions, ...).
            sweeper->SweepElement(topmost, 0);
        });

        // The internal group header mapping of a grouped ListView (ItemsControl forwards it to its items panel).
        LOG_OUTPUT(L"Step: IGroupHeaderMapping");
        Attempt(L"IGroupHeaderMapping", [&]()
        {
            auto list = safe_cast<xaml_controls::ListView^>(root->FindName(L"groupedList"));
            ComPtr<ISweepGroupHeaderMapping> mapping;
            if (FAILED(reinterpret_cast<IInspectable*>(list)->QueryInterface(IID_PPV_ARGS(&mapping))))
            {
                LOG_OUTPUT(L"IGroupHeaderMapping: not implemented");
                return;
            }
            auto view = dynamic_cast<xaml_data::ICollectionView^>(list->ItemsSource);
            ComPtr<abi_xaml::IDependencyObject> header;
            if (view != nullptr && view->CollectionGroups->Size > 0)
            {
                const HRESULT headerHr = mapping->HeaderFromGroup(reinterpret_cast<IInspectable*>(view->CollectionGroups->GetAt(0)), &header);
                LOG_OUTPUT(L"IGroupHeaderMapping.HeaderFromGroup returned %s", HResultText(headerHr).c_str());
            }
            if (!header)
            {
                reinterpret_cast<IInspectable*>(list)->QueryInterface(IID_PPV_ARGS(&header));
            }
            ComPtr<IInspectable> group;
            const HRESULT groupHr = mapping->GroupFromHeader(header.Get(), &group);
            LOG_OUTPUT(L"IGroupHeaderMapping.GroupFromHeader returned %s", HResultText(groupHr).c_str());
        });

        // Internal classes that the markup parser can create directly.
        LOG_OUTPUT(L"Step: internal classes created from markup");
        for (const TypeRow& row : c_typeRows)
        {
            if (row.RuntimeClassName[0] != L'\0' || c_markupSkips.count(row.Name) != 0)
            {
                continue;
            }
            std::wstring markup = std::wstring(L"<") + row.Name + L" xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'/>";
            try
            {
                auto created = xaml_markup::XamlReader::Load(Platform::StringReference(markup.c_str()));
                LOG_OUTPUT(L"%s: created from markup", row.Name);
                context.Inspect(reinterpret_cast<IInspectable*>(created), L"internal class from markup");
                SweepRelatedObjects(context, created);
                // Detached internal elements whose automation peers can be created on their own (some of them start
                // collapsed, and collapsed elements get no peer).
                if (c_markupPeerOwners.count(row.Name) != 0)
                {
                    auto createdElement = safe_cast<xaml::UIElement^>(created);
                    createdElement->Visibility = xaml::Visibility::Visible;
                    sweeper->SweepPeer(xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(createdElement), 0);
                }
            }
            catch (Platform::Exception^)
            {
            }
        }
    });

    struct Phase
    {
        const wchar_t* Name;
        std::function<xaml::DependencyObject^()> Open;
        std::function<void()> Close;
    };
    auto find = [&](const wchar_t* name) { return safe_cast<xaml::FrameworkElement^>(root->FindName(Platform::StringReference(name))); };
    const Phase phases[] =
    {
        { L"open ComboBox",
            [&]() -> xaml::DependencyObject^ { safe_cast<xaml_controls::ComboBox^>(find(L"comboBox"))->IsDropDownOpen = true; return find(L"comboBox"); },
            [&]() { safe_cast<xaml_controls::ComboBox^>(find(L"comboBox"))->IsDropDownOpen = false; } },
        { L"open CommandBar",
            [&]() -> xaml::DependencyObject^ { safe_cast<xaml_controls::CommandBar^>(find(L"commandBar"))->IsOpen = true; return find(L"commandBar"); },
            [&]() { safe_cast<xaml_controls::CommandBar^>(find(L"commandBar"))->IsOpen = false; } },
        { L"open SplitView pane",
            [&]() -> xaml::DependencyObject^ { safe_cast<xaml_controls::SplitView^>(find(L"splitView"))->IsPaneOpen = true; return find(L"splitView"); },
            [&]() { safe_cast<xaml_controls::SplitView^>(find(L"splitView"))->IsPaneOpen = false; } },
        { L"open MenuFlyout",
            [&]() -> xaml::DependencyObject^ { auto button = safe_cast<xaml_controls::Button^>(find(L"menuButton")); button->Flyout->ShowAt(button); return button; },
            [&]() { safe_cast<xaml_controls::Button^>(find(L"menuButton"))->Flyout->Hide(); } },
        { L"reopen MenuFlyout (items measured with accelerator text)",
            [&]() -> xaml::DependencyObject^ { auto button = safe_cast<xaml_controls::Button^>(find(L"menuButton")); button->Flyout->ShowAt(button); return button; },
            [&]() { safe_cast<xaml_controls::Button^>(find(L"menuButton"))->Flyout->Hide(); } },
        { L"open Flyout",
            [&]() -> xaml::DependencyObject^ { auto button = safe_cast<xaml_controls::Button^>(find(L"flyoutButton")); button->Flyout->ShowAt(button); return button; },
            [&]() { safe_cast<xaml_controls::Button^>(find(L"flyoutButton"))->Flyout->Hide(); } },
        { L"open ToolTip",
            [&]() -> xaml::DependencyObject^ { safe_cast<xaml_controls::ToolTip^>(xaml_controls::ToolTipService::GetToolTip(find(L"toolTipButton")))->IsOpen = true; return find(L"toolTipButton"); },
            [&]() { safe_cast<xaml_controls::ToolTip^>(xaml_controls::ToolTipService::GetToolTip(find(L"toolTipButton")))->IsOpen = false; } },
        { L"open CalendarDatePicker",
            [&]() -> xaml::DependencyObject^ { safe_cast<xaml_controls::CalendarDatePicker^>(find(L"calendarDatePicker"))->IsCalendarOpen = true; return find(L"calendarDatePicker"); },
            [&]() { safe_cast<xaml_controls::CalendarDatePicker^>(find(L"calendarDatePicker"))->IsCalendarOpen = false; } },
        { L"CalendarView year view",
            [&]() -> xaml::DependencyObject^ { safe_cast<xaml_controls::CalendarView^>(find(L"calendarView"))->DisplayMode = xaml_controls::CalendarViewDisplayMode::Year; return find(L"calendarView"); },
            [&]() { } },
        { L"CalendarView decade view",
            [&]() -> xaml::DependencyObject^ { safe_cast<xaml_controls::CalendarView^>(find(L"calendarView"))->DisplayMode = xaml_controls::CalendarViewDisplayMode::Decade; return find(L"calendarView"); },
            [&]() { safe_cast<xaml_controls::CalendarView^>(find(L"calendarView"))->DisplayMode = xaml_controls::CalendarViewDisplayMode::Month; } },
    };

    for (const Phase& phase : phases)
    {
        LOG_OUTPUT(L"Phase: %s", phase.Name);
        xaml::DependencyObject^ target = nullptr;
        RunOnUIThread([&]()
        {
            try
            {
                target = phase.Open();
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"%s: opening threw %s", phase.Name, HResultText(e->HResult).c_str());
            }
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            try
            {
                sweeper->SweepElement(target, 0);
                auto popups = xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(root->XamlRoot);
                for (unsigned int i = 0; i < popups->Size; ++i)
                {
                    sweeper->SweepElement(popups->GetAt(i), 0);
                    sweeper->SweepElement(popups->GetAt(i)->Child, 0);
                }
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"%s: sweeping threw %s", phase.Name, HResultText(e->HResult).c_str());
            }
        });
        RunOnUIThread([&]()
        {
            try
            {
                phase.Close();
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"%s: closing threw %s", phase.Name, HResultText(e->HResult).c_str());
            }
        });
        TestServices::WindowHelper->WaitForIdle();
    }

    size_t elements = 0;
    size_t peers = 0;
    RunOnUIThread([&]()
    {
        elements = sweeper->Elements();
        peers = sweeper->Peers();
        context.Report(L"SweepVisualTreeAndAutomationPeers");
        context.Release();
        sweeper.reset();
        root = nullptr;
    });

    LOG_OUTPUT(L"Swept %u elements and %u automation peers.", static_cast<unsigned int>(elements), static_cast<unsigned int>(peers));
    VERIFY_IS_TRUE(elements > 0);
    VERIFY_ARE_EQUAL(0u, static_cast<unsigned int>(context.Failures()));
}
namespace
{
    const wchar_t* const c_eventSceneMarkup = LR"(
<StackPanel xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
            xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" XYFocusKeyboardNavigation="Enabled">
  <StackPanel Orientation="Horizontal">
    <Border x:Name="pointerTarget" Width="60" Height="30" Background="Red"/>
    <ComboBox x:Name="editableCombo" IsEditable="True" Width="120"/>
    <Button x:Name="acceleratorButton" Content="accelerator"><Button.KeyboardAccelerators><KeyboardAccelerator Key="K" Modifiers="Control,Shift"/></Button.KeyboardAccelerators></Button>
  </StackPanel>
  <TextBox x:Name="textBox"/>
  <PasswordBox x:Name="passwordBox"/>
  <RichEditBox x:Name="richEditBox"/>
  <TextBlock x:Name="trimmed" Width="30" TextTrimming="CharacterEllipsis" Text="A long text that does not fit"/>
  <TextBlock x:Name="linkText">Go <Hyperlink x:Name="hyperlink">here</Hyperlink></TextBlock>
  <DatePicker x:Name="datePicker"/>
  <TimePicker x:Name="timePicker"/>
  <CalendarDatePicker x:Name="calendarDatePicker"/>
  <CalendarView x:Name="calendarView" Height="250"/>
  <Slider x:Name="slider"/>
  <SplitView x:Name="splitView" DisplayMode="Overlay" OpenPaneLength="80" Height="40"><SplitView.Pane><Button Content="pane"/></SplitView.Pane></SplitView>
  <ScrollViewer x:Name="scrollViewer" Height="60" VerticalAnchorRatio="0.5"><StackPanel><Border x:Name="tall" Height="300"/><Button x:Name="bringIntoView" Content="bring"/></StackPanel></ScrollViewer>
  <ListBox x:Name="listBox" Height="60"/>
  <Frame x:Name="frame" Height="40"/>
  <Button x:Name="first" Content="first"/>
  <Button x:Name="second" Content="second" IsFocusEngagementEnabled="True"/>
  <Button x:Name="removable" Content="removable"/>
  <Button x:Name="flyoutButton" Content="flyout"><Button.Flyout><Flyout><TextBlock Text="f"/></Flyout></Button.Flyout></Button>
  <Image x:Name="image" Width="10" Height="10"/>
  <Image x:Name="failingImage" Width="10" Height="10"/>
  <Hub x:Name="hub" Width="300" Height="60"><HubSection Header="1"/><HubSection Header="2"/><HubSection Header="3"/></Hub>
</StackPanel>)";

    // A handler that inspects the args it receives. The context is shared, so a late event never outlives it.
    auto Record(const std::shared_ptr<SweepContext>& context, const wchar_t* source)
    {
        return [context, source](Platform::Object^, Platform::Object^ args)
        {
            context->Inspect(reinterpret_cast<IInspectable*>(args), source);
        };
    }

    xaml::FrameworkElement^ FindIn(xaml::FrameworkElement^ root, const wchar_t* name)
    {
        return safe_cast<xaml::FrameworkElement^>(root->FindName(Platform::StringReference(name)));
    }

    xaml_controls::Button^ FindButtonByName(xaml::DependencyObject^ element, Platform::String^ name)
    {
        if (element == nullptr)
        {
            return nullptr;
        }
        auto button = dynamic_cast<xaml_controls::Button^>(element);
        if (button != nullptr && button->Name == name)
        {
            return button;
        }
        const int count = xaml_media::VisualTreeHelper::GetChildrenCount(element);
        for (int i = 0; i < count; ++i)
        {
            if (auto found = FindButtonByName(xaml_media::VisualTreeHelper::GetChild(element, i), name))
            {
                return found;
            }
        }
        return nullptr;
    }

    void InvokeThroughPeer(xaml_automation_peers::AutomationPeer^ peer)
    {
        if (peer == nullptr)
        {
            return;
        }
        if (auto invoke = dynamic_cast<xaml_automation::Provider::IInvokeProvider^>(peer->GetPattern(xaml_automation_peers::PatternInterface::Invoke)))
        {
            invoke->Invoke();
        }
    }
}

void GeneratedTypeSweepTests::SweepEventArgsAndScenarioObjects()
{
    TestCleanupWrapper cleanup;
    auto context = std::make_shared<SweepContext>();
    xaml_controls::StackPanel^ root = nullptr;
    xaml_controls::ContentDialog^ dialog = nullptr;
    xaml_media::LoadedImageSurface^ surface = nullptr;
    xaml::XamlRoot^ xamlRoot = nullptr;
    ComPtr<abi_xaml::Input::IFocusManagerStaticsPrivate> focusManagerPrivate;
    EventRegistrationToken focusedElementRemovedToken = {};
    wf::EventRegistrationToken renderingToken = {};
    wf::EventRegistrationToken renderedToken = {};
    wf::EventRegistrationToken gotFocusToken = {};
    wf::EventRegistrationToken lostFocusToken = {};
    wf::EventRegistrationToken gettingFocusToken = {};
    wf::EventRegistrationToken losingFocusToken = {};
    wf::EventRegistrationToken bindingFailedToken = {};
    wf::EventRegistrationToken resourceFailedToken = {};
    wf::EventRegistrationToken xamlRootChangedToken = {};

    auto runStep = [&](const wchar_t* name, const std::function<void()>& step)
    {
        LOG_OUTPUT(L"Step: %s", name);
        RunOnUIThread([&]()
        {
            try
            {
                step();
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"%s threw %s", name, HResultText(e->HResult).c_str());
            }
        });
        TestServices::WindowHelper->WaitForIdle();
    };

    // App-wide handlers are removed, and the dialog is closed, even if a step fails.
    auto releaseScene = [&]()
    {
        try { xaml_media::CompositionTarget::Rendering -= renderingToken; } catch (Platform::Exception^) {}
        try { xaml_media::CompositionTarget::Rendered -= renderedToken; } catch (Platform::Exception^) {}
        try { xaml_input::FocusManager::GotFocus -= gotFocusToken; } catch (Platform::Exception^) {}
        try { xaml_input::FocusManager::LostFocus -= lostFocusToken; } catch (Platform::Exception^) {}
        try { xaml_input::FocusManager::GettingFocus -= gettingFocusToken; } catch (Platform::Exception^) {}
        try { xaml_input::FocusManager::LosingFocus -= losingFocusToken; } catch (Platform::Exception^) {}
        try { xaml::Application::Current->DebugSettings->BindingFailed -= bindingFailedToken; } catch (Platform::Exception^) {}
        try { xaml::Application::Current->DebugSettings->XamlResourceReferenceFailed -= resourceFailedToken; } catch (Platform::Exception^) {}
        try { if (xamlRoot) { xamlRoot->Changed -= xamlRootChangedToken; } } catch (Platform::Exception^) {}
        if (focusManagerPrivate)
        {
            std::ignore = focusManagerPrivate->remove_FocusedElementRemoved(focusedElementRemovedToken);
            focusManagerPrivate.Reset();
        }
        try { if (dialog) { dialog->Hide(); } } catch (Platform::Exception^) {}
        dialog = nullptr;
        surface = nullptr;
        xamlRoot = nullptr;
        root = nullptr;
        context->Release();
    };
    // wil::scope_exit is noexcept: a failure to reach the UI thread is logged, not rethrown.
    auto removeHandlers = wil::scope_exit([&]()
    {
        try
        {
            RunOnUIThread([&]() { releaseScene(); });
        }
        catch (...)
        {
            LOG_OUTPUT(L"Releasing the event scene failed.");
        }
    });

    // Raise DebugSettings.BindingFailed and XamlResourceReferenceFailed without a debugger attached.
    TestServices::Utilities->SetForceDebugSettingsTracingEvents(TRUE);
    auto stopForcedTracing = wil::scope_exit([]()
    {
        try
        {
            TestServices::Utilities->SetForceDebugSettingsTracingEvents(FALSE);
        }
        catch (...)
        {
            LOG_OUTPUT(L"Restoring forced DebugSettings tracing events failed.");
        }
    });

    runStep(L"load scene and register handlers", [&]()
    {
        context->Initialize();
        root = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(Platform::StringReference(c_eventSceneMarkup)));

        auto textBox = safe_cast<xaml_controls::TextBox^>(FindIn(root, L"textBox"));
        textBox->TextChanging += ref new wf::TypedEventHandler<xaml_controls::TextBox^, xaml_controls::TextBoxTextChangingEventArgs^>(Record(context, L"TextBox.TextChanging"));
        textBox->BeforeTextChanging += ref new wf::TypedEventHandler<xaml_controls::TextBox^, xaml_controls::TextBoxBeforeTextChangingEventArgs^>(Record(context, L"TextBox.BeforeTextChanging"));
        textBox->TextChanged += ref new xaml_controls::TextChangedEventHandler(Record(context, L"TextBox.TextChanged"));
        textBox->SelectionChanging += ref new wf::TypedEventHandler<xaml_controls::TextBox^, xaml_controls::TextBoxSelectionChangingEventArgs^>(Record(context, L"TextBox.SelectionChanging"));
        // The clipboard handlers mark the operation handled, so the test never touches the system clipboard.
        textBox->CopyingToClipboard += ref new wf::TypedEventHandler<xaml_controls::TextBox^, xaml_controls::TextControlCopyingToClipboardEventArgs^>(
            [context](xaml_controls::TextBox^, xaml_controls::TextControlCopyingToClipboardEventArgs^ args)
            {
                args->Handled = true;
                context->Inspect(reinterpret_cast<IInspectable*>(args), L"TextBox.CopyingToClipboard");
            });
        textBox->CuttingToClipboard += ref new wf::TypedEventHandler<xaml_controls::TextBox^, xaml_controls::TextControlCuttingToClipboardEventArgs^>(
            [context](xaml_controls::TextBox^, xaml_controls::TextControlCuttingToClipboardEventArgs^ args)
            {
                args->Handled = true;
                context->Inspect(reinterpret_cast<IInspectable*>(args), L"TextBox.CuttingToClipboard");
            });
        textBox->Paste += ref new xaml_controls::TextControlPasteEventHandler(
            [context](Platform::Object^, xaml_controls::TextControlPasteEventArgs^ args)
            {
                args->Handled = true;
                context->Inspect(reinterpret_cast<IInspectable*>(args), L"TextBox.Paste");
            });
        textBox->GettingFocus += ref new wf::TypedEventHandler<xaml::UIElement^, xaml_input::GettingFocusEventArgs^>(Record(context, L"UIElement.GettingFocus"));
        textBox->LosingFocus += ref new wf::TypedEventHandler<xaml::UIElement^, xaml_input::LosingFocusEventArgs^>(Record(context, L"UIElement.LosingFocus"));
        textBox->IsEnabledChanged += ref new xaml::DependencyPropertyChangedEventHandler(Record(context, L"Control.IsEnabledChanged"));
        textBox->DataContextChanged += ref new wf::TypedEventHandler<xaml::FrameworkElement^, xaml::DataContextChangedEventArgs^>(Record(context, L"FrameworkElement.DataContextChanged"));
        textBox->SizeChanged += ref new xaml::SizeChangedEventHandler(Record(context, L"FrameworkElement.SizeChanged"));
        textBox->EffectiveViewportChanged += ref new wf::TypedEventHandler<xaml::FrameworkElement^, xaml::EffectiveViewportChangedEventArgs^>(Record(context, L"FrameworkElement.EffectiveViewportChanged"));

        safe_cast<xaml_controls::PasswordBox^>(FindIn(root, L"passwordBox"))->PasswordChanging +=
            ref new wf::TypedEventHandler<xaml_controls::PasswordBox^, xaml_controls::PasswordBoxPasswordChangingEventArgs^>(Record(context, L"PasswordBox.PasswordChanging"));
        auto richEditBox = safe_cast<xaml_controls::RichEditBox^>(FindIn(root, L"richEditBox"));
        richEditBox->TextChanging += ref new wf::TypedEventHandler<xaml_controls::RichEditBox^, xaml_controls::RichEditBoxTextChangingEventArgs^>(Record(context, L"RichEditBox.TextChanging"));
        richEditBox->SelectionChanging += ref new wf::TypedEventHandler<xaml_controls::RichEditBox^, xaml_controls::RichEditBoxSelectionChangingEventArgs^>(Record(context, L"RichEditBox.SelectionChanging"));
        safe_cast<xaml_controls::TextBlock^>(FindIn(root, L"trimmed"))->IsTextTrimmedChanged +=
            ref new wf::TypedEventHandler<xaml_controls::TextBlock^, xaml_controls::IsTextTrimmedChangedEventArgs^>(Record(context, L"TextBlock.IsTextTrimmedChanged"));
        safe_cast<xaml_docs::Hyperlink^>(root->FindName(L"hyperlink"))->Click +=
            ref new wf::TypedEventHandler<xaml_docs::Hyperlink^, xaml_docs::HyperlinkClickEventArgs^>(Record(context, L"Hyperlink.Click"));

        auto datePicker = safe_cast<xaml_controls::DatePicker^>(FindIn(root, L"datePicker"));
        datePicker->DateChanged += ref new wf::EventHandler<xaml_controls::DatePickerValueChangedEventArgs^>(Record(context, L"DatePicker.DateChanged"));
        datePicker->SelectedDateChanged += ref new wf::TypedEventHandler<xaml_controls::DatePicker^, xaml_controls::DatePickerSelectedValueChangedEventArgs^>(Record(context, L"DatePicker.SelectedDateChanged"));
        auto timePicker = safe_cast<xaml_controls::TimePicker^>(FindIn(root, L"timePicker"));
        timePicker->TimeChanged += ref new wf::EventHandler<xaml_controls::TimePickerValueChangedEventArgs^>(Record(context, L"TimePicker.TimeChanged"));
        timePicker->SelectedTimeChanged += ref new wf::TypedEventHandler<xaml_controls::TimePicker^, xaml_controls::TimePickerSelectedValueChangedEventArgs^>(Record(context, L"TimePicker.SelectedTimeChanged"));
        safe_cast<xaml_controls::CalendarDatePicker^>(FindIn(root, L"calendarDatePicker"))->DateChanged +=
            ref new wf::TypedEventHandler<xaml_controls::CalendarDatePicker^, xaml_controls::CalendarDatePickerDateChangedEventArgs^>(Record(context, L"CalendarDatePicker.DateChanged"));
        auto calendarView = safe_cast<xaml_controls::CalendarView^>(FindIn(root, L"calendarView"));
        calendarView->SelectedDatesChanged += ref new wf::TypedEventHandler<xaml_controls::CalendarView^, xaml_controls::CalendarViewSelectedDatesChangedEventArgs^>(Record(context, L"CalendarView.SelectedDatesChanged"));
        calendarView->CalendarViewDayItemChanging += ref new wf::TypedEventHandler<xaml_controls::CalendarView^, xaml_controls::CalendarViewDayItemChangingEventArgs^>(Record(context, L"CalendarView.CalendarViewDayItemChanging"));
        safe_cast<xaml_controls::Slider^>(FindIn(root, L"slider"))->ValueChanged +=
            ref new xaml_primitives::RangeBaseValueChangedEventHandler(Record(context, L"RangeBase.ValueChanged"));
        safe_cast<xaml_controls::SplitView^>(FindIn(root, L"splitView"))->PaneClosing +=
            ref new wf::TypedEventHandler<xaml_controls::SplitView^, xaml_controls::SplitViewPaneClosingEventArgs^>(Record(context, L"SplitView.PaneClosing"));

        auto scrollViewer = safe_cast<xaml_controls::ScrollViewer^>(FindIn(root, L"scrollViewer"));
        scrollViewer->ViewChanging += ref new wf::EventHandler<xaml_controls::ScrollViewerViewChangingEventArgs^>(
            [context](Platform::Object^, xaml_controls::ScrollViewerViewChangingEventArgs^ args)
            {
                context->Inspect(reinterpret_cast<IInspectable*>(args), L"ScrollViewer.ViewChanging");
                context->Inspect(reinterpret_cast<IInspectable*>(args->NextView), L"ScrollViewer.ViewChanging");
                context->Inspect(reinterpret_cast<IInspectable*>(args->FinalView), L"ScrollViewer.ViewChanging");
            });
        scrollViewer->ViewChanged += ref new wf::EventHandler<xaml_controls::ScrollViewerViewChangedEventArgs^>(Record(context, L"ScrollViewer.ViewChanged"));
        scrollViewer->AnchorRequested += ref new wf::TypedEventHandler<xaml_controls::ScrollViewer^, xaml_controls::AnchorRequestedEventArgs^>(Record(context, L"ScrollViewer.AnchorRequested"));
        FindIn(root, L"bringIntoView")->BringIntoViewRequested +=
            ref new wf::TypedEventHandler<xaml::UIElement^, xaml::BringIntoViewRequestedEventArgs^>(Record(context, L"UIElement.BringIntoViewRequested"));

        auto second = safe_cast<xaml_controls::Control^>(FindIn(root, L"second"));
        second->FocusEngaged += ref new wf::TypedEventHandler<xaml_controls::Control^, xaml_controls::FocusEngagedEventArgs^>(Record(context, L"Control.FocusEngaged"));
        second->FocusDisengaged += ref new wf::TypedEventHandler<xaml_controls::Control^, xaml_controls::FocusDisengagedEventArgs^>(Record(context, L"Control.FocusDisengaged"));
        second->NoFocusCandidateFound += ref new wf::TypedEventHandler<xaml::UIElement^, xaml_input::NoFocusCandidateFoundEventArgs^>(Record(context, L"UIElement.NoFocusCandidateFound"));

        auto listBox = safe_cast<xaml_controls::ListBox^>(FindIn(root, L"listBox"));
        listBox->ItemContainerGenerator->ItemsChanged += ref new xaml_primitives::ItemsChangedEventHandler(Record(context, L"ItemContainerGenerator.ItemsChanged"));

        auto frame = safe_cast<xaml_controls::Frame^>(FindIn(root, L"frame"));
        frame->Navigating += ref new xaml_navigation::NavigatingCancelEventHandler(Record(context, L"Frame.Navigating"));
        frame->Navigated += ref new xaml_navigation::NavigatedEventHandler(Record(context, L"Frame.Navigated"));
        frame->NavigationFailed += ref new xaml_navigation::NavigationFailedEventHandler(
            [context](Platform::Object^, xaml_navigation::NavigationFailedEventArgs^ args)
            {
                args->Handled = true;
                context->Inspect(reinterpret_cast<IInspectable*>(args), L"Frame.NavigationFailed");
            });
        frame->NavigationStopped += ref new xaml_navigation::NavigationStoppedEventHandler(Record(context, L"Frame.NavigationStopped"));

        safe_cast<xaml_controls::Button^>(FindIn(root, L"flyoutButton"))->Flyout->Closing +=
            ref new wf::TypedEventHandler<xaml_primitives::FlyoutBase^, xaml_primitives::FlyoutBaseClosingEventArgs^>(Record(context, L"FlyoutBase.Closing"));

        renderingToken = xaml_media::CompositionTarget::Rendering += ref new wf::EventHandler<Platform::Object^>(Record(context, L"CompositionTarget.Rendering"));
        renderedToken = xaml_media::CompositionTarget::Rendered += ref new wf::EventHandler<xaml_media::RenderedEventArgs^>(Record(context, L"CompositionTarget.Rendered"));
        gotFocusToken = xaml_input::FocusManager::GotFocus += ref new wf::EventHandler<xaml_input::FocusManagerGotFocusEventArgs^>(Record(context, L"FocusManager.GotFocus"));
        lostFocusToken = xaml_input::FocusManager::LostFocus += ref new wf::EventHandler<xaml_input::FocusManagerLostFocusEventArgs^>(Record(context, L"FocusManager.LostFocus"));
        gettingFocusToken = xaml_input::FocusManager::GettingFocus += ref new wf::EventHandler<xaml_input::GettingFocusEventArgs^>(Record(context, L"FocusManager.GettingFocus"));
        losingFocusToken = xaml_input::FocusManager::LosingFocus += ref new wf::EventHandler<xaml_input::LosingFocusEventArgs^>(Record(context, L"FocusManager.LosingFocus"));
        auto debugSettings = xaml::Application::Current->DebugSettings;
        bindingFailedToken = debugSettings->BindingFailed += ref new xaml::BindingFailedEventHandler(Record(context, L"DebugSettings.BindingFailed"));
        resourceFailedToken = debugSettings->XamlResourceReferenceFailed +=
            ref new wf::TypedEventHandler<xaml::DebugSettings^, xaml::XamlResourceReferenceFailedEventArgs^>(Record(context, L"DebugSettings.XamlResourceReferenceFailed"));

        textBox->KeyDown += ref new xaml_input::KeyEventHandler(Record(context, L"UIElement.KeyDown"));
        textBox->CharacterReceived += ref new wf::TypedEventHandler<xaml::UIElement^, xaml_input::CharacterReceivedRoutedEventArgs^>(Record(context, L"UIElement.CharacterReceived"));
        textBox->ContextMenuOpening += ref new xaml_controls::ContextMenuOpeningEventHandler(Record(context, L"TextBox.ContextMenuOpening"));
        root->NoFocusCandidateFound += ref new wf::TypedEventHandler<xaml::UIElement^, xaml_input::NoFocusCandidateFoundEventArgs^>(Record(context, L"UIElement.NoFocusCandidateFound"));
        root->ProcessKeyboardAccelerators += ref new wf::TypedEventHandler<xaml::UIElement^, xaml_input::ProcessKeyboardAcceleratorEventArgs^>(Record(context, L"UIElement.ProcessKeyboardAccelerators"));
        auto acceleratorButton = safe_cast<xaml::UIElement^>(FindIn(root, L"acceleratorButton"));
        acceleratorButton->KeyboardAccelerators->GetAt(0)->Invoked +=
            ref new wf::TypedEventHandler<xaml_input::KeyboardAccelerator^, xaml_input::KeyboardAcceleratorInvokedEventArgs^>(Record(context, L"KeyboardAccelerator.Invoked"));
        safe_cast<xaml_controls::ComboBox^>(FindIn(root, L"editableCombo"))->TextSubmitted +=
            ref new wf::TypedEventHandler<xaml_controls::ComboBox^, xaml_controls::ComboBoxTextSubmittedEventArgs^>(Record(context, L"ComboBox.TextSubmitted"));
        auto pointerTarget = FindIn(root, L"pointerTarget");
        pointerTarget->PointerEntered += ref new xaml_input::PointerEventHandler(
            [context](Platform::Object^, xaml_input::PointerRoutedEventArgs^ args)
            {
                context->Inspect(reinterpret_cast<IInspectable*>(args), L"UIElement.PointerEntered");
                context->Inspect(reinterpret_cast<IInspectable*>(args->Pointer), L"UIElement.PointerEntered");
            });
        pointerTarget->PointerPressed += ref new xaml_input::PointerEventHandler(Record(context, L"UIElement.PointerPressed"));
        pointerTarget->PointerReleased += ref new xaml_input::PointerEventHandler(Record(context, L"UIElement.PointerReleased"));
        safe_cast<xaml_controls::Hub^>(FindIn(root, L"hub"))->SectionsInViewChanged +=
            ref new xaml_controls::SectionsInViewChangedEventHandler(Record(context, L"Hub.SectionsInViewChanged"));
        safe_cast<xaml_controls::Image^>(FindIn(root, L"failingImage"))->ImageFailed += ref new xaml::ExceptionRoutedEventHandler(Record(context, L"Image.ImageFailed"));

        TestServices::WindowHelper->WindowContent = root;
    });

    if (!root)
    {
        VERIFY_FAIL(L"The event scene could not be set up.");
        return;
    }

    runStep(L"XamlRoot.Changed", [&]()
    {
        xamlRoot = root->XamlRoot;
        xamlRootChangedToken = xamlRoot->Changed += ref new wf::TypedEventHandler<xaml::XamlRoot^, xaml::XamlRootChangedEventArgs^>(Record(context, L"XamlRoot.Changed"));
        context->Inspect(reinterpret_cast<IInspectable*>(xamlRoot), L"XamlRoot");
        root->Width = 500;
    });
    TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(500, 400));
    TestServices::WindowHelper->WaitForIdle();

    runStep(L"text controls", [&]()
    {
        auto textBox = safe_cast<xaml_controls::TextBox^>(FindIn(root, L"textBox"));
        textBox->Text = L"abcdef";
        textBox->Select(0, 2);
        Attempt(L"CopySelectionToClipboard", [&]() { textBox->CopySelectionToClipboard(); });
        Attempt(L"CutSelectionToClipboard", [&]() { textBox->CutSelectionToClipboard(); });
        Attempt(L"PasteFromClipboard", [&]() { textBox->PasteFromClipboard(); });
        textBox->IsEnabled = false;
        textBox->IsEnabled = true;
        textBox->DataContext = L"data";
        safe_cast<xaml_controls::PasswordBox^>(FindIn(root, L"passwordBox"))->Password = L"secret";
        auto richEditBox = safe_cast<xaml_controls::RichEditBox^>(FindIn(root, L"richEditBox"));
        Attempt(L"RichEditBox text", [&]() { richEditBox->Document->SetText(::Microsoft::UI::Text::TextSetOptions::None, L"abcdef"); });
        Attempt(L"RichEditBox selection", [&]() { richEditBox->Document->Selection->SetRange(0, 2); });
    });

    runStep(L"date, time, range and split view controls", [&]()
    {
        auto calendar = ref new ::Windows::Globalization::Calendar();
        const wf::DateTime today = calendar->GetDateTime();
        auto datePicker = safe_cast<xaml_controls::DatePicker^>(FindIn(root, L"datePicker"));
        datePicker->Date = today;
        datePicker->SelectedDate = today;
        const wf::TimeSpan time = { 36000000000LL };
        auto timePicker = safe_cast<xaml_controls::TimePicker^>(FindIn(root, L"timePicker"));
        timePicker->Time = time;
        timePicker->SelectedTime = time;
        safe_cast<xaml_controls::CalendarDatePicker^>(FindIn(root, L"calendarDatePicker"))->Date = today;
        safe_cast<xaml_controls::CalendarView^>(FindIn(root, L"calendarView"))->SelectedDates->Append(today);
        safe_cast<xaml_controls::Slider^>(FindIn(root, L"slider"))->Value = 5;
        safe_cast<xaml_controls::SplitView^>(FindIn(root, L"splitView"))->IsPaneOpen = true;
    });

    runStep(L"close pane, scroll and bring into view", [&]()
    {
        safe_cast<xaml_controls::SplitView^>(FindIn(root, L"splitView"))->IsPaneOpen = false;
        safe_cast<xaml_controls::ScrollViewer^>(FindIn(root, L"scrollViewer"))->ChangeView(nullptr, 100.0, nullptr, true);
        FindIn(root, L"tall")->Height = 400;
        FindIn(root, L"bringIntoView")->StartBringIntoView();
    });

    runStep(L"focus", [&]()
    {
        safe_cast<xaml_controls::Control^>(FindIn(root, L"first"))->Focus(xaml::FocusState::Programmatic);
        auto second = safe_cast<xaml_controls::Control^>(FindIn(root, L"second"));
        second->Focus(xaml::FocusState::Keyboard);
        Attempt(L"IsFocusEngaged", [&]() { second->IsFocusEngaged = true; });
        Attempt(L"RemoveFocusEngagement", [&]() { second->RemoveFocusEngagement(); });
        auto options = ref new xaml_input::FindNextElementOptions();
        options->SearchRoot = second;
        Attempt(L"TryMoveFocus", [&]() { xaml_input::FocusManager::TryMoveFocus(xaml_input::FocusNavigationDirection::Up, options); });
        auto operation = xaml_input::FocusManager::TryFocusAsync(FindIn(root, L"first"), xaml::FocusState::Programmatic);
        operation->Completed = ref new wf::AsyncOperationCompletedHandler<xaml_input::FocusMovementResult^>(
            [context](wf::IAsyncOperation<xaml_input::FocusMovementResult^>^ completed, wf::AsyncStatus status)
            {
                if (status == wf::AsyncStatus::Completed)
                {
                    context->Inspect(reinterpret_cast<IInspectable*>(completed->GetResults()), L"FocusManager.TryFocusAsync");
                }
            });
    });

    runStep(L"items and navigation", [&]()
    {
        Attempt(L"ListBox virtualization", [&]()
        {
            auto listBox = safe_cast<xaml_controls::ListBox^>(FindIn(root, L"listBox"));
            listBox->Items->Append(L"first");
            listBox->UpdateLayout();
            if (auto panel = dynamic_cast<xaml_controls::VirtualizingStackPanel^>(listBox->ItemsPanelRoot))
            {
                panel->CleanUpVirtualizedItemEvent += ref new xaml_controls::CleanUpVirtualizedItemEventHandler(Record(context, L"VirtualizingStackPanel.CleanUpVirtualizedItemEvent"));
            }
            for (int i = 0; i < 100; ++i)
            {
                listBox->Items->Append(i.ToString());
            }
            listBox->ScrollIntoView(listBox->Items->GetAt(100));
        });
        auto frame = safe_cast<xaml_controls::Frame^>(FindIn(root, L"frame"));
        wxaml_interop::TypeName pageType = { L"Microsoft.UI.Xaml.Controls.Page", wxaml_interop::TypeKind::Metadata };
        Attempt(L"Frame.Navigate", [&]() { frame->Navigate(pageType, L"first"); });
        Attempt(L"Frame.Navigate with transition", [&]() { frame->Navigate(pageType, L"second", ref new xaml_animation::EntranceNavigationTransitionInfo()); });
        Attempt(L"Frame.BackStack", [&]()
        {
            context->Inspect(reinterpret_cast<IInspectable*>(frame->BackStack), L"Frame.BackStack");
            for (xaml_navigation::PageStackEntry^ entry : frame->BackStack)
            {
                context->Inspect(reinterpret_cast<IInspectable*>(entry), L"Frame.BackStack");
            }
        });
        Attempt(L"Frame.GoBack", [&]() { if (frame->CanGoBack) { frame->GoBack(); } });
    });

    runStep(L"flyout, hyperlink and command", [&]()
    {
        auto button = safe_cast<xaml_controls::Button^>(FindIn(root, L"flyoutButton"));
        Attempt(L"Flyout.ShowAt", [&]() { button->Flyout->ShowAt(button); });
        auto linkPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(FindIn(root, L"linkText"));
        auto children = linkPeer->GetChildren();
        for (unsigned int i = 0; children != nullptr && i < children->Size; ++i)
        {
            Attempt(L"invoke text peer child", [&]() { InvokeThroughPeer(children->GetAt(i)); });
        }
        auto command = ref new xaml_input::XamlUICommand();
        command->CanExecuteRequested += ref new wf::TypedEventHandler<xaml_input::XamlUICommand^, xaml_input::CanExecuteRequestedEventArgs^>(Record(context, L"XamlUICommand.CanExecuteRequested"));
        command->ExecuteRequested += ref new wf::TypedEventHandler<xaml_input::XamlUICommand^, xaml_input::ExecuteRequestedEventArgs^>(Record(context, L"XamlUICommand.ExecuteRequested"));
        Attempt(L"XamlUICommand.CanExecute", [&]() { command->CanExecute(nullptr); });
        Attempt(L"XamlUICommand.Execute", [&]() { command->Execute(nullptr); });
    });

    runStep(L"hide flyout and show dialog", [&]()
    {
        Attempt(L"Flyout.Hide", [&]() { safe_cast<xaml_controls::Button^>(FindIn(root, L"flyoutButton"))->Flyout->Hide(); });
        dialog = ref new xaml_controls::ContentDialog();
        dialog->XamlRoot = root->XamlRoot;
        dialog->Title = L"title";
        dialog->PrimaryButtonText = L"primary";
        dialog->CloseButtonText = L"close";
        dialog->Opened += ref new wf::TypedEventHandler<xaml_controls::ContentDialog^, xaml_controls::ContentDialogOpenedEventArgs^>(Record(context, L"ContentDialog.Opened"));
        dialog->Closed += ref new wf::TypedEventHandler<xaml_controls::ContentDialog^, xaml_controls::ContentDialogClosedEventArgs^>(Record(context, L"ContentDialog.Closed"));
        dialog->Closing += ref new wf::TypedEventHandler<xaml_controls::ContentDialog^, xaml_controls::ContentDialogClosingEventArgs^>(
            [context](xaml_controls::ContentDialog^, xaml_controls::ContentDialogClosingEventArgs^ args)
            {
                context->Inspect(reinterpret_cast<IInspectable*>(args), L"ContentDialog.Closing");
                auto deferral = args->GetDeferral();
                context->Inspect(reinterpret_cast<IInspectable*>(deferral), L"ContentDialog.Closing");
                deferral->Complete();
            });
        dialog->PrimaryButtonClick += ref new wf::TypedEventHandler<xaml_controls::ContentDialog^, xaml_controls::ContentDialogButtonClickEventArgs^>(
            [context](xaml_controls::ContentDialog^, xaml_controls::ContentDialogButtonClickEventArgs^ args)
            {
                context->Inspect(reinterpret_cast<IInspectable*>(args), L"ContentDialog.PrimaryButtonClick");
                auto deferral = args->GetDeferral();
                context->Inspect(reinterpret_cast<IInspectable*>(deferral), L"ContentDialog.PrimaryButtonClick");
                deferral->Complete();
            });
        dialog->ShowAsync();
    });

    runStep(L"click the dialog's primary button", [&]()
    {
        auto popups = xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(root->XamlRoot);
        for (unsigned int i = 0; i < popups->Size; ++i)
        {
            if (auto primary = FindButtonByName(popups->GetAt(i)->Child, L"PrimaryButton"))
            {
                InvokeThroughPeer(xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(primary));
                break;
            }
        }
    });

    runStep(L"binding failure and image sources", [&]()
    {
        auto bound = ref new xaml_controls::TextBlock();
        auto binding = ref new xaml_data::Binding();
        binding->Path = ref new xaml::PropertyPath(L"NoSuchProperty");
        context->Inspect(reinterpret_cast<IInspectable*>(binding->Path), L"PropertyPath");
        bound->DataContext = ref new xaml_controls::Button();
        Attempt(L"SetBinding", [&]() { bound->SetBinding(xaml_controls::TextBlock::TextProperty, binding); });
        context->Inspect(reinterpret_cast<IInspectable*>(bound->GetBindingExpression(xaml_controls::TextBlock::TextProperty)), L"BindingExpression");
        root->Children->Append(bound);

        surface = xaml_media::LoadedImageSurface::StartLoadFromUri(ref new wf::Uri(L"ms-appx:///GeneratedTypeSweepMissingImage.png"));
        context->Inspect(reinterpret_cast<IInspectable*>(surface), L"LoadedImageSurface");
        surface->LoadCompleted += ref new wf::TypedEventHandler<xaml_media::LoadedImageSurface^, xaml_media::LoadedImageSourceLoadCompletedEventArgs^>(Record(context, L"LoadedImageSurface.LoadCompleted"));

        auto svg = ref new xaml_imaging::SvgImageSource();
        svg->Opened += ref new wf::TypedEventHandler<xaml_imaging::SvgImageSource^, xaml_imaging::SvgImageSourceOpenedEventArgs^>(Record(context, L"SvgImageSource.Opened"));
        svg->OpenFailed += ref new wf::TypedEventHandler<xaml_imaging::SvgImageSource^, xaml_imaging::SvgImageSourceFailedEventArgs^>(Record(context, L"SvgImageSource.OpenFailed"));
        svg->UriSource = ref new wf::Uri(L"ms-appx:///GeneratedTypeSweepMissingImage.svg");
        safe_cast<xaml_controls::Image^>(FindIn(root, L"image"))->Source = svg;
    });

    runStep(L"objects created with arguments", [&]()
    {
        wxaml_interop::TypeName pageType = { L"Microsoft.UI.Xaml.Controls.Page", wxaml_interop::TypeKind::Metadata };
        const std::pair<const wchar_t*, std::function<Platform::Object^()>> factories[] =
        {
            { L"DataErrorsChangedEventArgs", [&]() -> Platform::Object^ { return ref new xaml_data::DataErrorsChangedEventArgs(L"property"); } },
            { L"PropertyChangedEventArgs", [&]() -> Platform::Object^ { return ref new xaml_data::PropertyChangedEventArgs(L"property"); } },
            { L"XamlSourceFocusNavigationRequest", [&]() -> Platform::Object^ { return ref new xaml_hosting::XamlSourceFocusNavigationRequest(xaml_hosting::XamlSourceFocusNavigationReason::Programmatic); } },
            { L"DragCompletedEventArgs", [&]() -> Platform::Object^ { return ref new xaml_primitives::DragCompletedEventArgs(1, 2, false); } },
            { L"DragDeltaEventArgs", [&]() -> Platform::Object^ { return ref new xaml_primitives::DragDeltaEventArgs(1, 2); } },
            { L"DragStartedEventArgs", [&]() -> Platform::Object^ { return ref new xaml_primitives::DragStartedEventArgs(1, 2); } },
            { L"NotifyCollectionChangedEventArgs", [&]() -> Platform::Object^ { return ref new xaml_interop::NotifyCollectionChangedEventArgs(xaml_interop::NotifyCollectionChangedAction::Reset, nullptr, nullptr, -1, -1); } },
            { L"SelectionChangedEventArgs", [&]() -> Platform::Object^ { return ref new xaml_controls::SelectionChangedEventArgs(ref new Platform::Collections::Vector<Platform::Object^>(), ref new Platform::Collections::Vector<Platform::Object^>()); } },
            { L"FontFamily", [&]() -> Platform::Object^ { return ref new xaml_media::FontFamily(L"Segoe UI"); } },
            { L"LinearGradientBrush (stops, angle)", [&]() -> Platform::Object^ { return ref new xaml_media::LinearGradientBrush(ref new xaml_media::GradientStopCollection(), 45.0); } },
            { L"SurfaceImageSource", [&]() -> Platform::Object^ { return ref new xaml_imaging::SurfaceImageSource(1, 1); } },
            { L"SurfaceImageSource (opaque)", [&]() -> Platform::Object^ { return ref new xaml_imaging::SurfaceImageSource(1, 1, true); } },
            { L"VirtualSurfaceImageSource", [&]() -> Platform::Object^ { return ref new xaml_imaging::VirtualSurfaceImageSource(1, 1); } },
            { L"VirtualSurfaceImageSource (opaque)", [&]() -> Platform::Object^ { return ref new xaml_imaging::VirtualSurfaceImageSource(1, 1, true); } },
            { L"WriteableBitmap", [&]() -> Platform::Object^ { return ref new xaml_imaging::WriteableBitmap(1, 1); } },
            { L"ItemIndexRange", [&]() -> Platform::Object^ { return ref new xaml_data::ItemIndexRange(0, 1); } },
            { L"PageStackEntry", [&]() -> Platform::Object^ { return ref new xaml_navigation::PageStackEntry(pageType, nullptr, nullptr); } },
            { L"PropertyMetadata", [&]() -> Platform::Object^ { return ref new xaml::PropertyMetadata(nullptr); } },
            { L"RoutedEvent", [&]() -> Platform::Object^ { return xaml::UIElement::PointerPressedEvent; } },
            { L"AutomationProperty", [&]() -> Platform::Object^ { return xaml_automation::AutomationElementIdentifiers::NameProperty; } },
            { L"ConnectedAnimationService", [&]() -> Platform::Object^ { return xaml_animation::ConnectedAnimationService::GetForCurrentView(); } },
        };
        for (const auto& factory : factories)
        {
            Attempt(factory.first, [&]()
            {
                context->Inspect(reinterpret_cast<IInspectable*>(factory.second()), factory.first);
            });
        }
    });
    runStep(L"resource failure, image failure, hub and connected animation", [&]()
    {
        Attempt(L"missing StaticResource", [&]()
        {
            xaml_markup::XamlReader::Load(L"<Border xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Background='{StaticResource GeneratedTypeSweepMissingKey}'/>");
        });
        Attempt(L"failing BitmapImage", [&]()
        {
            safe_cast<xaml_controls::Image^>(FindIn(root, L"failingImage"))->Source =
                ref new xaml_imaging::BitmapImage(ref new wf::Uri(L"ms-appx:///GeneratedTypeSweepMissingImage.png"));
        });
        Attempt(L"Hub.ScrollToSection", [&]()
        {
            auto hub = safe_cast<xaml_controls::Hub^>(FindIn(root, L"hub"));
            hub->ScrollToSection(hub->Sections->GetAt(2));
        });
        Attempt(L"ConnectedAnimation", [&]()
        {
            auto service = xaml_animation::ConnectedAnimationService::GetForCurrentView();
            auto animation = service->PrepareToAnimate(L"GeneratedTypeSweep", FindIn(root, L"first"));
            context->Inspect(reinterpret_cast<IInspectable*>(animation), L"ConnectedAnimation");
            animation->TryStart(FindIn(root, L"second"));
        });
        Attempt(L"IRawElementProviderSimple", [&]()
        {
            auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(FindIn(root, L"first"));
            ComPtr<abi_xaml::Automation::Peers::IAutomationPeerProtected> peerProtected;
            ComPtr<abi_xaml::Automation::Provider::IIRawElementProviderSimple> provider;
            if (SUCCEEDED(reinterpret_cast<IInspectable*>(peer)->QueryInterface(IID_PPV_ARGS(&peerProtected))) &&
                SUCCEEDED(peerProtected->ProviderFromPeer(reinterpret_cast<abi_xaml::Automation::Peers::IAutomationPeer*>(peer), &provider)))
            {
                context->Inspect(provider.Get(), L"AutomationPeer.ProviderFromPeer");
            }
        });
        Attempt(L"DebugSettings", [&]()
        {
            context->Inspect(reinterpret_cast<IInspectable*>(xaml::Application::Current->DebugSettings), L"Application.DebugSettings");
        });
    });

    {
        WindowAutoCloser window;
        runStep(L"window events", [&]()
        {
            window.Attach(ref new xaml::Window());
            window->Activated += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowActivatedEventArgs^>(Record(context, L"Window.Activated"));
            window->SizeChanged += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowSizeChangedEventArgs^>(Record(context, L"Window.SizeChanged"));
            window->VisibilityChanged += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowVisibilityChangedEventArgs^>(Record(context, L"Window.VisibilityChanged"));
            window->Closed += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowEventArgs^>(Record(context, L"Window.Closed"));
            auto content = ref new xaml_controls::Grid();
            window->Content = content;
            window->Activate();
            context->Inspect(reinterpret_cast<IInspectable*>(window.get()), L"Window");
            Attempt(L"AppWindow.Resize", [&]() { window->AppWindow->Resize(::Windows::Graphics::SizeInt32{ 320, 240 }); });
        });
        runStep(L"window content ancestors", [&]()
        {
            auto content = safe_cast<xaml::FrameworkElement^>(window->Content);
            context->Inspect(reinterpret_cast<IInspectable*>(content->XamlRoot), L"Window content XamlRoot");
            for (auto parent = xaml_media::VisualTreeHelper::GetParent(content); parent != nullptr; parent = xaml_media::VisualTreeHelper::GetParent(parent))
            {
                context->Inspect(reinterpret_cast<IInspectable*>(parent), L"Window content ancestor");
            }
        });
    }
    TestServices::WindowHelper->WaitForIdle();

    // Input-driven events: mouse over and click on a Border, and keyboard input to focused controls.
    LOG_OUTPUT(L"Step: mouse input");
    xaml::FrameworkElement^ pointerTarget = nullptr;
    RunOnUIThread([&]() { pointerTarget = FindIn(root, L"pointerTarget"); });
    TestServices::InputHelper->LeftMouseClick(pointerTarget);
    RunOnUIThread([&]() { pointerTarget = nullptr; });
    TestServices::WindowHelper->WaitForIdle();

    runStep(L"focus the text box", [&]() { safe_cast<xaml_controls::Control^>(FindIn(root, L"textBox"))->Focus(xaml::FocusState::Keyboard); });
    LOG_OUTPUT(L"Step: keyboard input to the text box");
    TestServices::KeyboardHelper->PressKeySequence(L"x");
    TestServices::KeyboardHelper->PressKeySequence(L"$d$_up#$u$_up");
    TestServices::KeyboardHelper->PressKeySequence(L"$d$_apps#$u$_apps");
    TestServices::WindowHelper->WaitForIdle();
    TestServices::KeyboardHelper->Escape();
    TestServices::WindowHelper->WaitForIdle();

    runStep(L"focus the accelerator button", [&]() { safe_cast<xaml_controls::Control^>(FindIn(root, L"acceleratorButton"))->Focus(xaml::FocusState::Keyboard); });
    LOG_OUTPUT(L"Step: keyboard accelerator");
    TestServices::KeyboardHelper->PressKeySequence(L"$d$_ctrl#$d$_shift#$d$_k#$u$_k#$u$_shift#$u$_ctrl");
    TestServices::WindowHelper->WaitForIdle();
    // The accelerator button is in the top row, so there is no focus candidate above it.
    TestServices::KeyboardHelper->PressKeySequence(L"$d$_up#$u$_up");
    TestServices::WindowHelper->WaitForIdle();

    runStep(L"focus the editable combo box", [&]() { safe_cast<xaml_controls::Control^>(FindIn(root, L"editableCombo"))->Focus(xaml::FocusState::Keyboard); });
    LOG_OUTPUT(L"Step: submit text in the editable combo box");
    TestServices::KeyboardHelper->PressKeySequence(L"y");
    TestServices::KeyboardHelper->PressKeySequence(L"$d$_enter#$u$_enter");
    TestServices::WindowHelper->WaitForIdle();

    runStep(L"private surface", [&]()
    {
        Attempt(L"LayoutTransitionElementUtilities", [&]()
        {
            auto source = FindIn(root, L"first");
            auto element = ::Microsoft::UI::Xaml::Internal::LayoutTransitionElementUtilities::CreateLayoutTransitionElement(source, root);
            context->Inspect(reinterpret_cast<IInspectable*>(element), L"LayoutTransitionElementUtilities");
            ::Microsoft::UI::Xaml::Internal::LayoutTransitionElementUtilities::DestroyLayoutTransitionElement(source, root, element);
        });
        Attempt(L"SecondaryContentRelationship", [&]()
        {
            auto relationship = ::Microsoft::UI::Xaml::Internal::SecondaryContentRelationship::CreateStaticElementRelationship(
                FindIn(root, L"scrollViewer"), FindIn(root, L"bringIntoView"), ref new xaml_media::CompositeTransform(), false, false);
            context->Inspect(reinterpret_cast<IInspectable*>(relationship), L"SecondaryContentRelationship");
        });
        Attempt(L"NavigationTransitionInfo.CreateStoryboards", [&]()
        {
            auto info = dynamic_cast<xaml_animation::INavigationTransitionInfoPrivate^>(ref new xaml_animation::EntranceNavigationTransitionInfo());
            auto storyboards = ref new Platform::Collections::Vector<xaml_animation::Storyboard^>();
            info->CreateStoryboards(FindIn(root, L"first"), xaml_animation::NavigationTrigger::NavigatingTo, storyboards);
            context->Inspect(reinterpret_cast<IInspectable*>(info), L"NavigationTransitionInfo");
        });
        Attempt(L"FindNextElementOptions.IgnoreOcclusivity", [&]()
        {
            auto options = dynamic_cast<xaml_input::IFindNextElementOptionsPrivate^>(ref new xaml_input::FindNextElementOptions());
            options->IgnoreOcclusivity = true;
            context->Inspect(reinterpret_cast<IInspectable*>(options), L"FindNextElementOptions");
        });
        Attempt(L"Frame navigation transition override", [&]()
        {
            auto frame = dynamic_cast<xaml_controls::IFramePrivate^>(FindIn(root, L"frame"));
            frame->SetNavigationTransitionInfoOverride(ref new xaml_animation::SuppressNavigationTransitionInfo());
        });
        Attempt(L"FocusManager.FocusedElementRemoved", [&]()
        {
            if (FAILED(GetFactory(RuntimeClass_Microsoft_UI_Xaml_Input_FocusManager, focusManagerPrivate))) { return; }
            auto handler = wrl::Callback<abi_xaml::Input::IFocusedElementRemovedEventHandler>(
                [context](IInspectable*, abi_xaml::Input::IFocusedElementRemovedEventArgs* args) -> HRESULT
                {
                    context->Inspect(args, L"FocusManager.FocusedElementRemoved");
                    return S_OK;
                });
            if (FAILED(focusManagerPrivate->add_FocusedElementRemoved(handler.Get(), &focusedElementRemovedToken))) { return; }
            safe_cast<xaml_controls::Control^>(FindIn(root, L"removable"))->Focus(xaml::FocusState::Programmatic);
        });
    });

    runStep(L"remove the focused element", [&]()
    {
        unsigned int index = 0;
        if (root->Children->IndexOf(FindIn(root, L"removable"), &index))
        {
            root->Children->RemoveAt(index);
        }
    });

    // The counters are read on the UI thread (app-wide handlers such as CompositionTarget.Rendering update them there)
    // and verified on the test thread.
    size_t inspected = 0;
    size_t failures = 0;
    RunOnUIThread([&]()
    {
        context->Report(L"SweepEventArgsAndScenarioObjects");
        inspected = context->Inspected();
        failures = context->Failures();
    });
    VERIFY_IS_TRUE(inspected > 0);
    VERIFY_ARE_EQUAL(0u, static_cast<unsigned int>(failures));
}

namespace
{
    // Internal classes (namespace Microsoft.UI.Xaml.Internal) that are not created from markup, with the reason.
    const std::map<std::wstring, const wchar_t*> c_internalMarkupSkips =
    {
        { L"TemplateContent", L"inspecting or releasing a TemplateContent created from markup terminates the test host (access violation)" },
        { L"VisualStateGroupCollection", L"creating it as a markup root trips a chk assert in the parser" },
    };

    // Enum types that no public property uses: XamlBindingHelper.ConvertValue creates their boxes from a member name.
    const std::pair<const wchar_t*, const wchar_t*> c_unusedEnumValues[] =
    {
        { L"Microsoft.UI.Xaml.Data.CollectionViewSortDirection", L"Descending" },
        { L"Microsoft.UI.Xaml.Input.GestureModes", L"Tapped" },
        { L"Microsoft.UI.Xaml.MarkupExtensionType", L"Binding" },
        { L"Microsoft.UI.Xaml.Internal.PointerDirection", L"PointerDirection_YAxis" },
        { L"Microsoft.UI.Xaml.Printing.PrintDocumentFormat", L"Vector" },
        { L"Microsoft.UI.Xaml.Media.TextFormattingMode", L"Display" },
        { L"Microsoft.UI.Xaml.Media.TextHintingMode", L"Animated" },
        { L"Microsoft.UI.Xaml.Media.TextRenderingMode", L"ClearType" },
    };

    // Internal enum-typed properties: setting a box on them makes the property system unbox it with the property's type.
    struct InternalEnumProperty
    {
        const wchar_t* Property;
        const wchar_t* OwnerMarkup; // nullptr: the value is set on a Border (the owner check then rejects it)
        const wchar_t* EnumType;
        const wchar_t* Value;
    };
    const InternalEnumProperty c_internalEnumProperties[] =
    {
        { L"i:ExternalObjectReference.MarkupExtensionType", nullptr, L"Microsoft.UI.Xaml.MarkupExtensionType", L"Binding" },
        { L"i:PointerAnimationUsingKeyFrames.PointerSource", L"<i:PointerAnimationUsingKeyFrames xmlns:i='using:Microsoft.UI.Xaml.Internal'/>",
            L"Microsoft.UI.Xaml.Internal.PointerDirection", L"PointerDirection_XAxis" },
    };

    Platform::Object^ ConvertToEnumBox(const wchar_t* enumType, const wchar_t* value)
    {
        wxaml_interop::TypeName type = { ref new Platform::String(enumType), wxaml_interop::TypeKind::Metadata };
        return xaml_markup::XamlBindingHelper::ConvertValue(type, ref new Platform::String(value));
    }
}

void GeneratedTypeSweepTests::SweepInternalAndPrivateRoutes()
{
    TestCleanupWrapper cleanup;
    auto context = std::make_shared<SweepContext>();
    xaml_controls::StackPanel^ root = nullptr;
    xaml_controls::ListView^ list = nullptr;
    xaml_controls::Border^ manipulationTarget = nullptr;

    auto runStep = [&](const wchar_t* name, const std::function<void()>& step)
    {
        LOG_OUTPUT(L"Step: %s", name);
        RunOnUIThread([&]()
        {
            try
            {
                step();
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"%s threw %s", name, HResultText(e->HResult).c_str());
            }
        });
        TestServices::WindowHelper->WaitForIdle();
    };

    // wil::scope_exit is noexcept: a failure to reach the UI thread is logged, not rethrown.
    auto releaseScene = wil::scope_exit([&]()
    {
        try
        {
            RunOnUIThread([&]()
            {
                list = nullptr;
                manipulationTarget = nullptr;
                root = nullptr;
                context->Release();
            });
        }
        catch (...)
        {
            LOG_OUTPUT(L"Releasing the route scene failed.");
        }
    });

    // The presentation XML namespace does not include Microsoft.UI.Xaml.Internal; a using: namespace resolves it.
    runStep(L"internal classes from markup", [&]()
    {
        context->Initialize();
        for (const TypeRow& row : c_typeRows)
        {
            if (row.RuntimeClassName[0] != L'\0' || c_markupSkips.count(row.Name) != 0)
            {
                continue;
            }
            const auto skip = c_internalMarkupSkips.find(row.Name);
            if (skip != c_internalMarkupSkips.end())
            {
                LOG_OUTPUT(L"%s: skipped (%s)", row.Name, skip->second);
                continue;
            }
            const std::wstring markup = std::wstring(L"<i:") + row.Name + L" xmlns:i='using:Microsoft.UI.Xaml.Internal'/>";
            try
            {
                LOG_OUTPUT(L"%s: loading from internal markup", row.Name);
                auto created = xaml_markup::XamlReader::Load(Platform::StringReference(markup.c_str()));
                LOG_OUTPUT(L"%s: created from internal markup", row.Name);
                context->Inspect(reinterpret_cast<IInspectable*>(created), L"internal class from internal markup");
            }
            catch (Platform::Exception^)
            {
            }
        }
    });

    runStep(L"enum boxes and internal enum properties", [&]()
    {
        for (const auto& entry : c_unusedEnumValues)
        {
            Attempt(entry.first, [&]()
            {
                context->Inspect(reinterpret_cast<IInspectable*>(ConvertToEnumBox(entry.first, entry.second)), L"enum box");
            });
        }
        for (const InternalEnumProperty& entry : c_internalEnumProperties)
        {
            Attempt(entry.Property, [&]()
            {
                const std::wstring markup = std::wstring(L"<Setter xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:i='using:Microsoft.UI.Xaml.Internal' Property='")
                    + entry.Property + L"'/>";
                auto setter = safe_cast<xaml::Setter^>(xaml_markup::XamlReader::Load(Platform::StringReference(markup.c_str())));
                auto owner = entry.OwnerMarkup
                    ? safe_cast<xaml::DependencyObject^>(xaml_markup::XamlReader::Load(Platform::StringReference(entry.OwnerMarkup)))
                    : ref new xaml_controls::Border();
                owner->SetValue(setter->Property, ConvertToEnumBox(entry.EnumType, entry.Value));
            });
        }
    });

    runStep(L"binding expressions, binding sources, collection changes and transition storyboards", [&]()
    {
        Attempt(L"Button.Command binding expressions", [&]()
        {
            // The command's label and access key are bound to the button with direct-source binding expressions.
            auto button = ref new xaml_controls::Button();
            button->Command = ref new xaml_input::XamlUICommand();
            context->Inspect(reinterpret_cast<IInspectable*>(button->ReadLocalValue(xaml_controls::ContentControl::ContentProperty)), L"Button.Command binding expression");
            context->Inspect(reinterpret_cast<IInspectable*>(button->ReadLocalValue(xaml::UIElement::AccessKeyProperty)), L"Button.Command binding expression");
        });
        Attempt(L"ScalarTransition binding source", [&]()
        {
            auto text = ref new xaml_controls::TextBlock();
            auto binding = ref new xaml_data::Binding();
            binding->Source = ref new xaml::ScalarTransition();
            binding->Path = ref new xaml::PropertyPath(L"Duration");
            text->SetBinding(xaml_controls::TextBlock::TextProperty, binding);
        });
        Attempt(L"CommandBar.PrimaryCommands.VectorChanged", [&]()
        {
            auto commandBar = ref new xaml_controls::CommandBar();
            commandBar->PrimaryCommands->VectorChanged +=
                ref new ::Windows::Foundation::Collections::VectorChangedEventHandler<xaml_controls::ICommandBarElement^>(
                    [context](::Windows::Foundation::Collections::IObservableVector<xaml_controls::ICommandBarElement^>^, ::Windows::Foundation::Collections::IVectorChangedEventArgs^ args)
                    {
                        context->Inspect(reinterpret_cast<IInspectable*>(args), L"CommandBar.PrimaryCommands.VectorChanged");
                    });
            commandBar->PrimaryCommands->Append(ref new xaml_controls::AppBarButton());
        });
        Attempt(L"composed NavigationTransitionInfo.CreateStoryboards", [&]()
        {
            // An app class derived from NavigationTransitionInfo: the base class creates the storyboards.
            ComPtr<SweepOuter> outer;
            const HRESULT hr = wrl::MakeAndInitialize<SweepOuter>(&outer,
                SweepOuter::Creator([](IInspectable* outerObject, IInspectable** inner, IInspectable** instance)
                {
                    CompositionStage stage = CompositionStage::Factory;
                    return ComposePlain(RuntimeClass_Microsoft_UI_Xaml_Media_Animation_NavigationTransitionInfo,
                        &abi_xaml::Media::Animation::INavigationTransitionInfoFactory::CreateInstance, outerObject, inner, instance, stage);
                }));
            if (FAILED(hr) || !outer)
            {
                LOG_OUTPUT(L"Composing NavigationTransitionInfo failed with %s", HResultText(hr).c_str());
                return;
            }
            auto info = dynamic_cast<xaml_animation::INavigationTransitionInfoPrivate^>(reinterpret_cast<Platform::Object^>(static_cast<IInspectable*>(outer.Get())));
            if (info != nullptr)
            {
                auto storyboards = ref new Platform::Collections::Vector<xaml_animation::Storyboard^>();
                info->CreateStoryboards(ref new xaml_controls::Border(), xaml_animation::NavigationTrigger::NavigatingTo, storyboards);
            }
        });
    });

    runStep(L"load the live scene", [&]()
    {
        root = ref new xaml_controls::StackPanel();

        auto selector = ref new GeneratedTypeSweepLocal::SweepTemplateSelector();
        selector->ItemTemplate = safe_cast<xaml::DataTemplate^>(xaml_markup::XamlReader::Load(
            L"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><TextBlock Text='{Binding}'/></DataTemplate>"));
        list = ref new xaml_controls::ListView();
        list->Height = 100;
        list->ItemTemplateSelector = selector;
        for (int i = 0; i < 50; ++i)
        {
            list->Items->Append(i.ToString());
        }
        root->Children->Append(list);

        manipulationTarget = ref new xaml_controls::Border();
        manipulationTarget->Width = 240;
        manipulationTarget->Height = 80;
        manipulationTarget->Background = ref new xaml_media::SolidColorBrush(::Microsoft::UI::Colors::Red);
        manipulationTarget->ManipulationMode = xaml_input::ManipulationModes::All;
        manipulationTarget->ManipulationInertiaStarting += ref new xaml_input::ManipulationInertiaStartingEventHandler(
            [context](Platform::Object^, xaml_input::ManipulationInertiaStartingRoutedEventArgs^ args)
            {
                context->Inspect(reinterpret_cast<IInspectable*>(args), L"UIElement.ManipulationInertiaStarting");
                context->Inspect(reinterpret_cast<IInspectable*>(args->TranslationBehavior), L"UIElement.ManipulationInertiaStarting");
                context->Inspect(reinterpret_cast<IInspectable*>(args->RotationBehavior), L"UIElement.ManipulationInertiaStarting");
                context->Inspect(reinterpret_cast<IInspectable*>(args->ExpansionBehavior), L"UIElement.ManipulationInertiaStarting");
            });
        root->Children->Append(manipulationTarget);

        TestServices::WindowHelper->WindowContent = root;
    });
    if (!list || !manipulationTarget)
    {
        VERIFY_FAIL(L"The route scene could not be set up.");
        return;
    }

    // Scrolling makes the items panel recycle containers through the ListView's recycling context.
    runStep(L"scroll the list", [&]() { list->ScrollIntoView(list->Items->GetAt(list->Items->Size - 1)); });
    runStep(L"IContainerRecyclingContext", [&]()
    {
        ComPtr<ISweepContainerRecyclingContext> recycling;
        if (FAILED(reinterpret_cast<IInspectable*>(list)->QueryInterface(IID_PPV_ARGS(&recycling))))
        {
            LOG_OUTPUT(L"IContainerRecyclingContext: not implemented");
            return;
        }
        LOG_OUTPUT(L"PrepareForItemRecycling returned %s", HResultText(recycling->PrepareForItemRecycling(reinterpret_cast<IInspectable*>(list->Items->GetAt(0)))).c_str());
        // A content control that was never virtualized is asked for its selected content template.
        auto candidate = ref new xaml_controls::ContentControl();
        ComPtr<abi_xaml::IUIElement> candidateElement;
        if (SUCCEEDED(reinterpret_cast<IInspectable*>(candidate)->QueryInterface(IID_PPV_ARGS(&candidateElement))))
        {
            BOOLEAN compatible = FALSE;
            LOG_OUTPUT(L"IsCompatible returned %s", HResultText(recycling->IsCompatible(candidateElement.Get(), &compatible)).c_str());
        }
        LOG_OUTPUT(L"StopRecycling returned %s", HResultText(recycling->StopRecycling()).c_str());
    });

    // A failure in a Navigated handler is reported through Frame.NavigationFailed.
    {
        DisableErrorReportingScopeGuard disableErrorReporting;
        runStep(L"Frame.NavigationFailed", [&]()
        {
            auto frame = ref new xaml_controls::Frame();
            frame->Navigated += ref new xaml_navigation::NavigatedEventHandler(
                [](Platform::Object^, xaml_navigation::NavigationEventArgs^)
                {
                    throw ref new Platform::NotImplementedException();
                });
            frame->NavigationFailed += ref new xaml_navigation::NavigationFailedEventHandler(
                [context](Platform::Object^, xaml_navigation::NavigationFailedEventArgs^ args)
                {
                    args->Handled = true;
                    context->Inspect(reinterpret_cast<IInspectable*>(args), L"Frame.NavigationFailed");
                });
            root->Children->Append(frame);
            wxaml_interop::TypeName pageType = { L"Microsoft.UI.Xaml.Controls.Page", wxaml_interop::TypeKind::Metadata };
            Attempt(L"Frame.Navigate", [&]() { frame->Navigate(pageType, L"page"); });
        });
    }

    // Image sources that load from the test package: a bitmap reports its download progress, an SVG is opened.
    auto imageEvents = std::make_shared<std::atomic<int>>(0);
    runStep(L"image source events", [&]()
    {
        auto bitmap = ref new xaml_imaging::BitmapImage();
        bitmap->DownloadProgress += ref new xaml_imaging::DownloadProgressEventHandler(
            [context](Platform::Object^, xaml_imaging::DownloadProgressEventArgs^ args)
            {
                context->Inspect(reinterpret_cast<IInspectable*>(args), L"BitmapImage.DownloadProgress");
            });
        bitmap->ImageOpened += ref new xaml::RoutedEventHandler([imageEvents](Platform::Object^, xaml::RoutedEventArgs^) { ++*imageEvents; });
        bitmap->ImageFailed += ref new xaml::ExceptionRoutedEventHandler([imageEvents](Platform::Object^, xaml::ExceptionRoutedEventArgs^) { ++*imageEvents; });
        bitmap->UriSource = ref new wf::Uri(L"ms-appx:///resources/native/external/foundation/graphics/image/rainier_2048x1536.png");
        auto bitmapImage = ref new xaml_controls::Image();
        bitmapImage->Width = 40;
        bitmapImage->Height = 30;
        bitmapImage->Source = bitmap;
        root->Children->Append(bitmapImage);

        auto svg = ref new xaml_imaging::SvgImageSource();
        svg->Opened += ref new wf::TypedEventHandler<xaml_imaging::SvgImageSource^, xaml_imaging::SvgImageSourceOpenedEventArgs^>(
            [context, imageEvents](xaml_imaging::SvgImageSource^, xaml_imaging::SvgImageSourceOpenedEventArgs^ args)
            {
                ++*imageEvents;
                context->Inspect(reinterpret_cast<IInspectable*>(args), L"SvgImageSource.Opened");
            });
        svg->OpenFailed += ref new wf::TypedEventHandler<xaml_imaging::SvgImageSource^, xaml_imaging::SvgImageSourceFailedEventArgs^>(
            [imageEvents](xaml_imaging::SvgImageSource^, xaml_imaging::SvgImageSourceFailedEventArgs^) { ++*imageEvents; });
        svg->UriSource = ref new wf::Uri(L"ms-appx:///resources/native/external/foundation/graphics/image/msft.svg");
        auto svgImage = ref new xaml_controls::Image();
        svgImage->Width = 40;
        svgImage->Height = 30;
        svgImage->Source = svg;
        root->Children->Append(svgImage);
    });
    // Decoding is asynchronous: wait (bounded) until both images reported opened or failed.
    for (int i = 0; i < 20 && imageEvents->load() < 2; ++i)
    {
        TestServices::WindowHelper->WaitForIdle();
        ::Sleep(100);
    }
    LOG_OUTPUT(L"Image source events: %d of 2", imageEvents->load());

    // A mouse manipulation with translation inertia.
    LOG_OUTPUT(L"Step: mouse manipulation");
    {
        xaml::FrameworkElement^ target = nullptr;
        RunOnUIThread([&]() { target = manipulationTarget; });
        // InputHelper::MouseDrag leaves the button pressed.
        auto releaseButton = wil::scope_exit([&]()
        {
            try
            {
                TestServices::InputHelper->MouseButtonUp(target, 100, 0, MouseButton::Left);
            }
            catch (...)
            {
                LOG_OUTPUT(L"Releasing the mouse button failed.");
            }
        });
        TestServices::InputHelper->MouseDrag(target, -100, 0, target, 100, 0, MouseButton::Left);
        releaseButton.reset();
        RunOnUIThread([&]() { target = nullptr; });
    }
    TestServices::WindowHelper->WaitForIdle();

    runStep(L"XamlIsland", [&]()
    {
        auto island = ref new xaml::XamlIsland();
        context->Inspect(reinterpret_cast<IInspectable*>(island), L"XamlIsland", false /*dedupe*/);
        delete island;
    });

    size_t inspected = 0;
    size_t failures = 0;
    RunOnUIThread([&]()
    {
        context->Report(L"SweepInternalAndPrivateRoutes");
        inspected = context->Inspected();
        failures = context->Failures();
    });
    VERIFY_IS_TRUE(inspected > 0);
    VERIFY_ARE_EQUAL(0u, static_cast<unsigned int>(failures));
}

} } } } } }
