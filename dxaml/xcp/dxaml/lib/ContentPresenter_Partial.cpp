// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include "ContentPresenter.g.h"
#include "FrameworkElementAutomationPeer.g.h"
#include "FaceplateContentPresenterAutomationPeer.g.h"
#include "TextBlock.g.h"
#include "PropertyChangedParamsHelper.h"
#include "Binding.g.h"
#include "DefaultValueConverter.h"
#include "StaticStore.h"
#include <cwchar>
#include <string>

using namespace DirectUI;
using namespace DirectUISynonyms;

namespace
{
    std::wstring FormatNumericWithSpec(double doubleVal, INT64 intVal, UINT64 uintVal, bool isSignedInt, bool isUnsignedInt, const std::wstring& spec)
    {
        if (spec.empty())
        {
            return {};
        }

        wchar_t code = spec[0];
        int precision = -1;
        if (spec.size() > 1)
        {
            bool allDigits = true;
            int parsed = 0;
            for (size_t i = 1; i < spec.size(); ++i)
            {
                if (spec[i] >= L'0' && spec[i] <= L'9')
                {
                    parsed = parsed * 10 + (spec[i] - L'0');
                }
                else
                {
                    allDigits = false;
                    break;
                }
            }
            if (allDigits)
            {
                precision = parsed;
            }
        }

        wchar_t buf[128] = {};
        int written = 0;
        switch (code)
        {
        case L'F':
        case L'f':
        case L'N':
        case L'n':
            written = swprintf_s(buf, L"%.*f", precision >= 0 ? precision : 2, doubleVal);
            break;
        case L'E':
            written = swprintf_s(buf, L"%.*E", precision >= 0 ? precision : 6, doubleVal);
            break;
        case L'e':
            written = swprintf_s(buf, L"%.*e", precision >= 0 ? precision : 6, doubleVal);
            break;
        case L'G':
            written = precision >= 0 ? swprintf_s(buf, L"%.*G", precision, doubleVal) : swprintf_s(buf, L"%G", doubleVal);
            break;
        case L'g':
            written = precision >= 0 ? swprintf_s(buf, L"%.*g", precision, doubleVal) : swprintf_s(buf, L"%g", doubleVal);
            break;
        case L'P':
        case L'p':
            written = swprintf_s(buf, L"%.*f%%", precision >= 0 ? precision : 2, doubleVal * 100.0);
            break;
        case L'D':
        case L'd':
            if (isSignedInt)
            {
                written = precision >= 0 ? swprintf_s(buf, L"%0*lld", precision, static_cast<long long>(intVal)) : swprintf_s(buf, L"%lld", static_cast<long long>(intVal));
            }
            else if (isUnsignedInt)
            {
                written = precision >= 0 ? swprintf_s(buf, L"%0*llu", precision, static_cast<unsigned long long>(uintVal)) : swprintf_s(buf, L"%llu", static_cast<unsigned long long>(uintVal));
            }
            break;
        case L'X':
        case L'x':
            if (isSignedInt || isUnsignedInt)
            {
                unsigned long long hexVal = isUnsignedInt ? static_cast<unsigned long long>(uintVal) : static_cast<unsigned long long>(intVal);
                const wchar_t* fmt = (code == L'X') ? (precision >= 0 ? L"%0*llX" : L"%llX") : (precision >= 0 ? L"%0*llx" : L"%llx");
                written = precision >= 0 ? swprintf_s(buf, fmt, precision, hexVal) : swprintf_s(buf, fmt, hexVal);
            }
            break;
        default:
            break;
        }

        return written > 0 ? std::wstring(buf, written) : std::wstring();
    }

    _Check_return_ HRESULT FormatInspectableValue(
        _In_opt_ IInspectable* value,
        const std::wstring& spec,
        _Out_ std::wstring* result)
    {
        result->clear();
        if (!value)
        {
            return S_OK;
        }

        ctl::ComPtr<wf::IPropertyValue> spPropVal;
        if (SUCCEEDED(value->QueryInterface(IID_PPV_ARGS(&spPropVal))) && spPropVal)
        {
            wf::PropertyType propType = wf::PropertyType_Empty;
            IFC_RETURN(spPropVal->get_Type(&propType));

            if (!spec.empty())
            {
                bool isNumeric = true;
                bool isSignedInt = false;
                bool isUnsignedInt = false;
                double doubleVal = 0.0;
                INT64 intVal = 0;
                UINT64 uintVal = 0;

                switch (propType)
                {
                case wf::PropertyType_UInt8:
                    { BYTE v = 0; IFC_RETURN(spPropVal->GetUInt8(&v)); uintVal = v; doubleVal = v; isUnsignedInt = true; break; }
                case wf::PropertyType_Int16:
                    { INT16 v = 0; IFC_RETURN(spPropVal->GetInt16(&v)); intVal = v; doubleVal = v; isSignedInt = true; break; }
                case wf::PropertyType_UInt16:
                    { UINT16 v = 0; IFC_RETURN(spPropVal->GetUInt16(&v)); uintVal = v; doubleVal = v; isUnsignedInt = true; break; }
                case wf::PropertyType_Int32:
                    { INT32 v = 0; IFC_RETURN(spPropVal->GetInt32(&v)); intVal = v; doubleVal = v; isSignedInt = true; break; }
                case wf::PropertyType_UInt32:
                    { UINT32 v = 0; IFC_RETURN(spPropVal->GetUInt32(&v)); uintVal = v; doubleVal = v; isUnsignedInt = true; break; }
                case wf::PropertyType_Int64:
                    { INT64 v = 0; IFC_RETURN(spPropVal->GetInt64(&v)); intVal = v; doubleVal = static_cast<double>(v); isSignedInt = true; break; }
                case wf::PropertyType_UInt64:
                    { UINT64 v = 0; IFC_RETURN(spPropVal->GetUInt64(&v)); uintVal = v; doubleVal = static_cast<double>(v); isUnsignedInt = true; break; }
                case wf::PropertyType_Single:
                    { FLOAT v = 0; IFC_RETURN(spPropVal->GetSingle(&v)); doubleVal = v; break; }
                case wf::PropertyType_Double:
                    { DOUBLE v = 0; IFC_RETURN(spPropVal->GetDouble(&v)); doubleVal = v; break; }
                default:
                    isNumeric = false;
                    break;
                }

                if (isNumeric)
                {
                    std::wstring formatted = FormatNumericWithSpec(doubleVal, intVal, uintVal, isSignedInt, isUnsignedInt, spec);
                    if (!formatted.empty())
                    {
                        *result = std::move(formatted);
                        return S_OK;
                    }
                }
            }

            if (ValueConversionHelpers::CanConvertValueToString(propType))
            {
                wrl_wrappers::HString strVal;
                IFC_RETURN(ValueConversionHelpers::ConvertValueToString(spPropVal.Get(), propType, strVal.GetAddressOf()));
                UINT32 len = 0;
                const wchar_t* raw = strVal.GetRawBuffer(&len);
                if (raw && len > 0)
                {
                    result->assign(raw, len);
                }
                return S_OK;
            }
        }

        wrl_wrappers::HString strObj;
        ctl::ComPtr<xaml_data::ICustomPropertyProvider> spProvider;
        if (SUCCEEDED(value->QueryInterface(IID_PPV_ARGS(&spProvider))) && spProvider)
        {
            IFC_RETURN(spProvider->GetStringRepresentation(strObj.GetAddressOf()));
        }
        else
        {
            IFC_RETURN(value->GetRuntimeClassName(strObj.GetAddressOf()));
        }

        UINT32 len = 0;
        const wchar_t* raw = strObj.GetRawBuffer(&len);
        if (raw && len > 0)
        {
            result->assign(raw, len);
        }
        return S_OK;
    }

    class StringFormatValueConverter :
        public xaml_data::IValueConverter,
        public ctl::ComBase
    {
    public:
        _Check_return_ HRESULT Initialize(_In_ const xstring_ptr& format)
        {
            m_strFormat = format;
            return S_OK;
        }

        IFACEMETHOD(Convert)(
            _In_ IInspectable* value,
            wxaml_interop::TypeName /*targetType*/,
            _In_opt_ IInspectable* /*parameter*/,
            _In_ HSTRING /*language*/,
            _Outptr_ IInspectable** returnValue) override
        {
            *returnValue = nullptr;

            const wchar_t* rawFmt = m_strFormat.GetBuffer();
            size_t fmtLen = m_strFormat.GetCount();
            if (!rawFmt || fmtLen == 0)
            {
                std::wstring plain;
                IFC_RETURN(FormatInspectableValue(value, {}, &plain));
                wrl_wrappers::HStringReference hstr(plain.c_str(), static_cast<UINT32>(plain.size()));
                IFC_RETURN(StaticStore::GetPropertyValueStaticsNoRef()->CreateString(hstr.Get(), returnValue));
                return S_OK;
            }

            std::wstring fmt(rawFmt, fmtLen);
            // Strip XAML leading "{}" escape prefix if present.
            if (fmt.size() >= 2 && fmt[0] == L'{' && fmt[1] == L'}')
            {
                fmt.erase(0, 2);
            }

            std::wstring output;
            if (fmt.find(L"{0") == std::wstring::npos)
            {
                // Shorthand specifier (e.g. "F2", "X4", "D3")
                IFC_RETURN(FormatInspectableValue(value, fmt, &output));
            }
            else
            {
                output.reserve(fmt.size() + 16);
                for (size_t i = 0; i < fmt.size(); )
                {
                    if (fmt[i] == L'{')
                    {
                        if (i + 1 < fmt.size() && fmt[i + 1] == L'{')
                        {
                            output.push_back(L'{');
                            i += 2;
                            continue;
                        }

                        size_t closePos = fmt.find(L'}', i + 1);
                        if (closePos != std::wstring::npos)
                        {
                            std::wstring token = fmt.substr(i + 1, closePos - i - 1);
                            if (token == L"0" || (token.size() >= 2 && token[0] == L'0' && token[1] == L':'))
                            {
                                std::wstring spec = token.size() > 2 ? token.substr(2) : std::wstring();
                                std::wstring formatted;
                                IFC_RETURN(FormatInspectableValue(value, spec, &formatted));
                                output.append(formatted);
                                i = closePos + 1;
                                continue;
                            }
                        }
                    }
                    else if (fmt[i] == L'}' && i + 1 < fmt.size() && fmt[i + 1] == L'}')
                    {
                        output.push_back(L'}');
                        i += 2;
                        continue;
                    }

                    output.push_back(fmt[i]);
                    ++i;
                }
            }

            wrl_wrappers::HStringReference hstr(output.c_str(), static_cast<UINT32>(output.size()));
            IFC_RETURN(StaticStore::GetPropertyValueStaticsNoRef()->CreateString(hstr.Get(), returnValue));
            return S_OK;
        }

        IFACEMETHOD(ConvertBack)(
            _In_ IInspectable* /*value*/,
            wxaml_interop::TypeName /*targetType*/,
            _In_opt_ IInspectable* /*parameter*/,
            _In_ HSTRING /*language*/,
            _Outptr_ IInspectable** /*returnValue*/) override
        {
            return E_NOTIMPL;
        }

    protected:
        HRESULT QueryInterfaceImpl(_In_ REFIID iid, _Outptr_ void** object) override
        {
            if (InlineIsEqualGUID(iid, __uuidof(xaml_data::IValueConverter)))
            {
                *object = static_cast<xaml_data::IValueConverter*>(this);
            }
            else
            {
                return ctl::ComBase::QueryInterfaceImpl(iid, object);
            }

            AddRefOuter();
            return S_OK;
        }

    private:
        xstring_ptr m_strFormat;
    };
}

_Check_return_ HRESULT ContentPresenter::OnContentTemplateChangedImpl(
    _In_ xaml::IDataTemplate* oldContentTemplate,
    _In_ xaml::IDataTemplate* newContentTemplate)
{
    HRESULT hr = S_OK; // WARNING_IGNORES_FAILURES
    ctl::ComPtr<IDataTemplate> spContentTemplate;
    ctl::ComPtr<IDataTemplateSelector> spContentTemplateSelector;
    ctl::ComPtr<IInspectable> spContent;

    if (!newContentTemplate)
    {
        IFC(get_ContentTemplateSelector(&spContentTemplateSelector));

        if (spContentTemplateSelector)
        {
            IFC(get_Content(&spContent));
            IFC(spContentTemplateSelector->SelectTemplate(spContent.Get(), this, &spContentTemplate));
        }

        IFC(put_SelectedContentTemplate(spContentTemplate.Get()));
    }

Cleanup:
    RRETURN(S_OK);
}

_Check_return_ HRESULT
ContentPresenter::OnContentTemplateChangedCallback(
    _In_ CDependencyObject* pTarget,
    _In_ const PropertyChangedParams& args)
{
    HRESULT hr = S_OK;
    ctl::ComPtr<DependencyObject> spTarget;
    ctl::ComPtr<ContentPresenter> spContentPresenter;
    ctl::ComPtr<IInspectable> spOldValue, spNewValue;
    ctl::ComPtr<IDataTemplate> spOldContentTemplate;
    ctl::ComPtr<IDataTemplate> spNewContentTemplate;

    IFC(DXamlCore::GetCurrent()->GetPeer(pTarget, &spTarget));
    IFC(spTarget.As(&spContentPresenter));

    IFC(PropertyChangedParamsHelper::GetObjects(args, &spOldValue, &spNewValue));
    IFC(spOldValue.As(&spOldContentTemplate));
    IFC(spNewValue.As(&spNewContentTemplate));

    IFC(spContentPresenter->OnContentTemplateChangedProtected(spOldContentTemplate.Get(), spNewContentTemplate.Get()));

Cleanup:
    return hr;
}

_Check_return_ HRESULT ContentPresenter::OnContentTemplateSelectorChangedImpl(
    _In_ xaml_controls::IDataTemplateSelector* oldContentTemplateSelector,
    _In_ xaml_controls::IDataTemplateSelector* newContentTemplateSelector)
{
    HRESULT hr = S_OK; // WARNING_IGNORES_FAILURES
    ctl::ComPtr<IDataTemplate> spContentTemplate;
    ctl::ComPtr<IInspectable> spContent;

    IFC(get_ContentTemplate(&spContentTemplate));
    if (!spContentTemplate)
    {
        if (newContentTemplateSelector)
        {
            IFC(get_Content(&spContent));
            IFC(newContentTemplateSelector->SelectTemplate(spContent.Get(), this, &spContentTemplate));
        }

        IFC(put_SelectedContentTemplate(spContentTemplate.Get()));
    }

Cleanup:
    RRETURN(S_OK);
}

_Check_return_ HRESULT
ContentPresenter::OnContentTemplateSelectorChangedCallback(
    _In_ CDependencyObject* pTarget,
    _In_ const PropertyChangedParams& args)
{
    HRESULT hr = S_OK;
    ctl::ComPtr<DependencyObject> spTarget;
    ctl::ComPtr<ContentPresenter> spContentPresenter;
    ctl::ComPtr<IInspectable> spOldValue, spNewValue;
    ctl::ComPtr<IDataTemplateSelector> spOldContentTemplateSelector;
    ctl::ComPtr<IDataTemplateSelector> spNewContentTemplateSelector;

    IFC(DXamlCore::GetCurrent()->GetPeer(pTarget, &spTarget));
    IFC(spTarget.As(&spContentPresenter));

    IFC(PropertyChangedParamsHelper::GetObjects(args, &spOldValue, &spNewValue));
    IFC(spOldValue.As(&spOldContentTemplateSelector));
    IFC(spNewValue.As(&spNewContentTemplateSelector));

    IFC(spContentPresenter->OnContentTemplateSelectorChangedProtected(spOldContentTemplateSelector.Get(), spNewContentTemplateSelector.Get()));

Cleanup:
    return hr;
}

_Check_return_
HRESULT
ContentPresenter::OnChildrenCleared(
    _In_ CDependencyObject* nativeTarget)
{
    HRESULT hr = S_OK;
    ctl::ComPtr<DependencyObject> spTarget;
    ctl::ComPtr<xaml_controls::IContentPresenter> spContentPresenter;

    IFCPTR(nativeTarget);

    IFC(DXamlCore::GetCurrent()->GetPeer(nativeTarget, &spTarget));
    IFC(spTarget.As(&spContentPresenter));

    IFC(spContentPresenter.Cast<ContentPresenter>()->OnChildrenCleared());

Cleanup:
    RRETURN(hr);
}

//------------------------------------------------------------------------
//
//  Method: BindDefaultTextBlock
//
//  Synopsis:
//      Create the Binding for the TextBlock contained in the default template
//
//      The Target Template is
//
//      <Grid>
//        <TextBlock Text="{Binding ZZZ}" HorizontalAlignment="Left" VerticalAlignment="Top" />
//      </Grid>
//      or
//        <TextBlock Text="{Binding ZZZ}" HorizontalAlignment="Left" VerticalAlignment="Top" />
//
//      depending on a quirk
//
//      where ZZZ can be NULL for "standalone" ContentPresenter
//      or the DisplayMemberPath when used in a list control
//
//------------------------------------------------------------------------
_Check_return_
HRESULT
ContentPresenter::BindDefaultTextBlock(
    _In_ CTextBlock* pTextBlock,
    _In_opt_ const xstring_ptr *pstrBindingPath,
    _In_opt_ const xstring_ptr *pstrContentStringFormat)
{
    HRESULT hr = S_OK;
    ctl::ComPtr<DependencyObject> spTextBlockAsDO;
    ctl::ComPtr<ITextBlock> spTextBlock;
    const CDependencyProperty* pTextProperty = MetadataAPI::GetDependencyPropertyByIndex(KnownPropertyIndex::TextBlock_Text);
    ctl::ComPtr<Binding> spTextBinding;

    ASSERT(pTextBlock != NULL);
    IFC(DXamlCore::GetCurrent()->GetPeer(pTextBlock, &spTextBlockAsDO));
    IFC(spTextBlockAsDO.As(&spTextBlock));

#if DBG
    {
        ctl::ComPtr<IBindingExpression> spBindingExpression;
        IFC(spTextBlock.Cast<TextBlock>()->GetBindingExpression(pTextProperty, &spBindingExpression));
        ASSERT(!spBindingExpression);
    }
#endif

    IFC(ctl::make<Binding>(&spTextBinding));

    if (pstrBindingPath)
    {
        xruntime_string_ptr strRuntimeBindingPath;
        IFC(pstrBindingPath->Promote(&strRuntimeBindingPath));
        IFC(spTextBinding->SetPathString(strRuntimeBindingPath.GetHSTRING()));
    }

    if (pstrContentStringFormat && !pstrContentStringFormat->IsNullOrEmpty())
    {
        ctl::ComPtr<StringFormatValueConverter> spConverter;
        IFC(ctl::make(*pstrContentStringFormat, &spConverter));
        IFC(spTextBinding->put_Converter(spConverter.Get()));
    }

    IFC(spTextBinding->put_Mode(xaml_data::BindingMode_OneWay));
    IFC(spTextBlock.Cast<TextBlock>()->SetBinding(pTextProperty, spTextBinding.Get()));
Cleanup:
    RRETURN(hr);
}

// Create FaceplateContentPresenterAutomationPeer to represent the ContentPresenter when used as Faceplate for ComboBox.
IFACEMETHODIMP ContentPresenter::OnCreateAutomationPeer(_Outptr_ xaml_automation_peers::IAutomationPeer** ppAutomationPeer)
{
   HRESULT hr = S_OK;

   IFCPTR(ppAutomationPeer);
   *ppAutomationPeer = nullptr;

   if (m_fIsFaceplateForComboBox)
   {
       ctl::ComPtr<FaceplateContentPresenterAutomationPeer> spAutomationPeer;
       IFC(ActivationAPI::ActivateAutomationInstance(KnownTypeIndex::FaceplateContentPresenterAutomationPeer, GetHandle(), spAutomationPeer.GetAddressOf()));
       IFC(spAutomationPeer->put_Owner(this));
       *ppAutomationPeer = spAutomationPeer.Detach();
   }

Cleanup:
    RRETURN(hr);
}
