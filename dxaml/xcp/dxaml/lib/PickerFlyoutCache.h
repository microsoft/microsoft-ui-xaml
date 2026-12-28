// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace DirectUI
{
    // Private to one on-page picker. The pending operation owns its own reference:
    // discarding the cache must not cancel an in-flight selection or change its result.
    class PickerFlyoutCache
    {
    public:
        void Clear()
        {
            ++m_generation;
            m_flyout.Clear();
            m_language.Release();
        }

        template<typename TFlyout, typename TOwnerInterface, typename TResult, typename TOwner, typename TTarget>
        _Check_return_ HRESULT Show(
            TOwner* owner,
            const ctl::WeakRefPtr& weakOwner,
            PickerFlyoutCache TOwner::*cacheMember,
            TTarget* target,
            HRESULT (*prepare)(IInspectable*, IInspectable*, IInspectable**),
            wf::IAsyncOperationCompletedHandler<TResult>* handler,
            TrackerPtr<wf::IAsyncInfo>& pending)
        {
            if (pending || m_preparing)
            {
                return S_OK;
            }
            IFCPTR_RETURN(handler);
            IFCPTR_RETURN(prepare);

            ctl::ComPtr<wf::IAsyncOperation<TResult>> operation;
            ctl::ComPtr<wf::IAsyncInfo> info;
            {
                m_preparing = true;
                auto reset = wil::scope_exit([this] { m_preparing = false; });
                ctl::ComPtr<xaml::IFrameworkElement> placement(static_cast<xaml::IFrameworkElement*>(target));
                wrl_wrappers::HString language;
                xaml::FlowDirection direction;
                IFC_RETURN(placement->get_Language(language.GetAddressOf()));
                IFC_RETURN(placement->get_FlowDirection(&direction));
                const auto theme = target->GetHandle()->GetTheme();
                if (m_flyout)
                {
                    // Acceptance can synchronously reopen the picker before the previous flyout has closed.
                    ctl::ComPtr<xaml_primitives::IFlyoutBase> flyoutBase;
                    ctl::ComPtr<xaml::IXamlRoot> flyoutRoot;
                    ctl::ComPtr<xaml::IXamlRoot> placementRoot;
                    BOOLEAN isOpen;
                    INT32 languageComparison;
                    IFC_RETURN(m_flyout.As(&flyoutBase));
                    IFC_RETURN(flyoutBase->get_IsOpen(&isOpen));
                    IFC_RETURN(flyoutBase->get_XamlRoot(&flyoutRoot));
                    IFC_RETURN(target->get_XamlRoot(&placementRoot));
                    IFC_RETURN(WindowsCompareStringOrdinal(language.Get(), m_language.Get(), &languageComparison));
                    if (isOpen || (flyoutRoot && flyoutRoot.Get() != placementRoot.Get()) ||
                        !target->IsInLiveTree() || theme != m_theme || direction != m_direction || languageComparison != 0)
                    {
                        Clear();
                    }
                }

                const auto generation = m_generation;
                auto discardOnFailure = wil::scope_exit([this, generation]
                {
                    if (generation == m_generation)
                    {
                        Clear();
                    }
                });
                ctl::ComPtr<IInspectable> prepared;
                ctl::ComPtr<TFlyout> flyout;
                IFC_RETURN(prepare(ctl::as_iinspectable(owner), m_flyout.Get(), &prepared));
                IFC_RETURN(prepared.As(&flyout));
                IFC_RETURN(flyout->ShowAtAsync(placement.Get(), &operation));
                IFC_RETURN(operation.As(&info));
                owner->SetPtrValue(pending, info.Get());
                if (generation == m_generation && owner->IsInLiveTree() && target->IsInLiveTree())
                {
                    owner->SetPtrValue(m_flyout, prepared.Get());
                    m_theme = theme;
                    m_direction = direction;
                    m_language.Attach(language.Detach());
                    RememberOwner<TOwnerInterface>(owner, weakOwner, cacheMember);
                }
                discardOnFailure.release();
            }

            // A handler installed on an already completed operation can run inline.
            const HRESULT hr = operation->put_Completed(handler);
            if (FAILED(hr))
            {
                if (pending.Get() == info.Get())
                {
                    pending.Clear();
                    Clear();
                }
                IGNOREHR(info->Cancel());
                IFC_RETURN(hr);
            }
            return S_OK;
        }

    private:
        template<typename TOwnerInterface, typename TOwner>
        static void RememberOwner(TOwner* owner, const ctl::WeakRefPtr& weakOwner, PickerFlyoutCache TOwner::*cacheMember)
        {
            // Only the most recent owner of each picker kind keeps a flyout on this UI thread.
            static thread_local ctl::WeakRefPtr lastOwner;
            auto previous = lastOwner.AsOrNull<TOwnerInterface>();
            auto previousOwner = static_cast<TOwner*>(previous.Get());
            if (previousOwner != owner)
            {
                lastOwner = weakOwner;
                if (previousOwner)
                {
                    (previousOwner->*cacheMember).Clear();
                }
            }
        }

        TrackerPtr<IInspectable> m_flyout;
        wrl_wrappers::HString m_language;
        Theming::Theme m_theme{};
        xaml::FlowDirection m_direction{};
        unsigned int m_generation{};
        bool m_preparing{};
    };
}
