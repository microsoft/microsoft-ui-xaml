// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "TrackerCollections.h"

namespace DirectUI
{
    // The value of Validation.Errors. Apps see a read-only IVectorView<ValidationError>. An ErrorTemplate binds to the
    // same object, so it is also an observable IVector<Object>, which is what indexer bindings and ItemsSource listen to.
    class __declspec(novtable) ValidationErrorCollection
        : public ReadOnlyObservableTrackerCollection<IInspectable*>
        , public wfc::IVectorView<xaml_controls::ValidationError*>
        , public wfc::IIterable<xaml_controls::ValidationError*>
    {
        using Base = ReadOnlyObservableTrackerCollection<IInspectable*>;
        using TypedView = wfc::IVectorView<xaml_controls::ValidationError*>;
        using TypedIterable = wfc::IIterable<xaml_controls::ValidationError*>;

    protected:
        ValidationErrorCollection() = default;

        INSPECTABLE_CLASS(L"Windows.Foundation.Collections.IVectorView`1<Microsoft.UI.Xaml.Controls.ValidationError>");

        BEGIN_INTERFACE_MAP(ValidationErrorCollection, Base)
            INTERFACE_ENTRY(ValidationErrorCollection, TypedView)
            INTERFACE_ENTRY(ValidationErrorCollection, TypedIterable)
        END_INTERFACE_MAP(ValidationErrorCollection, Base)

        _Check_return_ HRESULT QueryInterfaceImpl(_In_ REFIID iid, _Outptr_ void** object) override
        {
            if (InlineIsEqualGUID(iid, __uuidof(TypedView)))
            {
                *object = static_cast<TypedView*>(this);
            }
            else if (InlineIsEqualGUID(iid, __uuidof(TypedIterable)))
            {
                *object = static_cast<TypedIterable*>(this);
            }
            else
            {
                return Base::QueryInterfaceImpl(iid, object);
            }

            this->AddRefOuter();
            return S_OK;
        }

    public:
        using Base::GetAt;
        using Base::IndexOf;
        using Base::First;

        IFACEMETHODIMP GetAt(_In_ UINT index, _Outptr_ xaml_controls::IValidationError** item) override
        {
            IFC_RETURN(CheckThread());
            IFCEXPECTRC_RETURN(index < Size(), E_BOUNDS);

            ctl::ComPtr<IInspectable> error;
            IFC_RETURN(Base::GetAt(index, &error));
            IFC_RETURN(error.CopyTo(item));
            return S_OK;
        }

        IFACEMETHODIMP get_Size(_Out_ UINT* value) override
        {
            IFC_RETURN(CheckThread());
            *value = Size();
            return S_OK;
        }

        IFACEMETHODIMP IndexOf(_In_opt_ xaml_controls::IValidationError* item, _Out_ UINT* index, _Out_ BOOLEAN* found) override
        {
            IFC_RETURN(CheckThread());
            return Base::IndexOf(item, index, found);
        }

        IFACEMETHODIMP First(_Outptr_ wfc::IIterator<xaml_controls::ValidationError*>** iterator) override
        {
            using Iterator = TrackerIterator<xaml_controls::ValidationError*, TypedView>;

            IFC_RETURN(CheckThread());
            ctl::ComPtr<wfc::IIterator<xaml_controls::ValidationError*>> result;
            IFC_RETURN(ctl::ComObject<Iterator>::CreateInstance(result.ReleaseAndGetAddressOf()));
            result.Cast<Iterator>()->SetCollection(this);
            *iterator = result.Detach();
            return S_OK;
        }
    };

    // The empty value that all elements of a thread without errors share. It lives as long as the thread's core and never
    // changes, so it does not store VectorChanged handlers. A stored handler would keep its owner alive until shutdown.
    class __declspec(novtable) EmptyValidationErrorCollection
        : public ValidationErrorCollection
    {
    protected:
        EmptyValidationErrorCollection() = default;

    public:
        IFACEMETHODIMP add_VectorChanged(_In_ wfc::VectorChangedEventHandler<IInspectable*>* handler, _Out_ EventRegistrationToken* token) final
        {
            token->value = reinterpret_cast<INT64>(handler);
            return S_OK;
        }

        IFACEMETHODIMP remove_VectorChanged(EventRegistrationToken) final
        {
            return S_OK;
        }
    };
}
