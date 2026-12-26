// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

XAML_ABI_NAMESPACE_BEGIN namespace Microsoft { namespace UI { namespace Xaml { namespace Controls
{

    class PickerFlyoutPresenter :
        public PickerFlyoutPresenterGenerated
    {

    public:
        PickerFlyoutPresenter() {}

        _Check_return_ HRESULT SetTitle(_In_ HSTRING title);

        // IUIElementOverrides
        _Check_return_ HRESULT
        OnCreateAutomationPeerImpl(
            _Outptr_ xaml::Automation::Peers::IAutomationPeer **returnValue) override;

    protected:
        _Check_return_ HRESULT OnApplyTemplateImpl() override;

    protected:
        ~PickerFlyoutPresenter() {}

        _Check_return_ HRESULT InitializeImpl(_In_opt_ IInspectable* pOuter) override;

    private:

        Private::TrackerPtr<xaml_controls::ITextBlock> _tpTitlePresenter;
        wrl_wrappers::HString _title;
    };

    ActivatableClassWithFactory(PickerFlyoutPresenter, PickerFlyoutPresenterFactory);
}}}} XAML_ABI_NAMESPACE_END
