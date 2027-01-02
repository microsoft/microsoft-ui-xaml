// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

//  Abstract:
//      Expression used to evaluate template bindings.

#pragma once

#include "BindingExpressionBase.g.h"

namespace DirectUI
{
    class Control;

    // Expression used to evaluate template bindings.  The core will create
    // TemplateBindingExpressions by calling the SetTemplateBinding callbacks
    // that are also defined below on TemplateBindingExpression.
    //
    // Reference ownership notes:
    // This class implements IDPChangedEventHandler directly (rather than using a
    // separate handler object) to save one heap allocation per template binding.
    // When attached, the source Control's DPChangedEventSource holds a strong
    // reference to this expression via its TrackerPtr handler list. This does NOT
    // create a reference cycle because m_pSource is a weak reference back to the
    // Control. The expression stays alive as long as it's registered with the
    // event source, which is correct - OnDetach must be called to unregister
    // before the expression can be destroyed.
    class TemplateBindingExpression :
        public BindingExpressionBase,
        public IDPChangedEventHandler
    {

    protected:
        TemplateBindingExpression() = default;

        // Destroys an instance of the TemplateBindingExpression class.
        ~TemplateBindingExpression() override;

    private:
        IWeakReference* m_pSource = nullptr;                  // The source instance
        const CDependencyProperty* m_pSourceProperty = nullptr;  // The source property
        DependencyObject* m_pTarget = nullptr;                // The target instance (this is a weak reference)
        const CDependencyProperty* m_pTargetProperty = nullptr;  // The target property
        bool m_bRequiresRuntimeTypeCheck = false;          // Flag indicating whether a runtime type check is required when getting the value from the target
        bool m_bRegisteredForPropertyChanges = false;      // Flag indicating whether we've registered with the source's property changed event
        // Flag indicating whether we should ignore source updates.
        // If the effective source property is an on-demand property, then retrieving its value
        // can cause it to be created, which will then trigger a property changed notification
        // (which it probably shouldn't do, but also probably a decade too late to fix that) and
        // *that* will cause badness if it's happening during initial connection of the binding
        // due to the subsequent attempt to refresh the expression while the corresponding EffectiveValueEntry
        // in the value table is only partially initialized.
        bool m_ignoreSourcePropertyChanges = false;

        // Refresh the expression when the source property has been changed.
        _Check_return_ HRESULT OnSourcePropertyChanged();

        // Release the target's value when the source has got another template.
        _Check_return_ HRESULT OnSourceTemplateChanged();

        // Determine whether a value is compatible with a given source type.
        static _Check_return_ HRESULT IsValidValueForUpdate(
            _In_ IInspectable* pValue,
            _In_ const CClassInfo* pTypeInfo,
            _Out_ bool* pbIsValid);

        // Determine whether two property types are compatible and whether they
        // are potentially compatible but require a runtime type check.
        static _Check_return_ HRESULT ArePropertyTypesCompatible(
            _In_ const CClassInfo* pSourceType,
            _In_ const CClassInfo* pTargetType,
            _Out_ bool* pbTypesAreCompatible,
            _Out_ bool* pbRequiresRuntimeTypeCheck);

        // Create and set a template binding from the source property of the
        // source Control to the target property of the target DependencyObject.
        // This method is called by the four callbacks used to set template
        // bindings.
        static _Check_return_ HRESULT SetTemplateBinding(
            _In_ Control* pSource,
            _In_ const CDependencyProperty* pSourceProperty,
            _In_ DependencyObject* pTarget,
            _In_ const CDependencyProperty* pTargetProperty);

        // Gets or sets the Source weak reference
        _Check_return_ HRESULT get_Source(
            _Outptr_ Control** ppSource);
        _Check_return_ HRESULT put_Source(
            _In_ Control* pSource);

    public:
        // Initializes a new instance of the TemplateBindingExpression class.
        static _Check_return_ HRESULT Create(
            _In_ Control* pSource,
            _In_ const CDependencyProperty* pSourceProperty,
            _In_ bool bRequiresRuntimeTypeCheck,
            _Out_ TemplateBindingExpression** ppExpression);

    // BindingExpressionBase members
        // Gets a value indicating whether the value can be set.
        // TemplateBindings are always removed if a new value is set, so this
        // always returns FALSE.
        _Check_return_ HRESULT GetCanSetValue(_Out_ bool *pValue) override;

        // Gets a value indicating whether the expression has been associated
        // with a target.
        bool GetIsAssociated() override;

        // Attach the expression to a specific property on the target object.
        _Check_return_ HRESULT OnAttach(
            _In_ DependencyObject* pTarget,
            _In_ const CDependencyProperty* pTargetProperty) override;

        // Detach the expression from the target object.
        _Check_return_ HRESULT OnDetach() override;

        // Get the value of the target object's target property.
        _Check_return_ HRESULT GetValue(
            _In_ DependencyObject* pObject,
            _In_ const CDependencyProperty* pProperty,
            _Out_ IInspectable** ppValue) override;

    // Callbacks
        // Set a template binding between two properties on two objects.  This
        // is a callback from the core.
        static _Check_return_ HRESULT SetTemplateBinding(
            _In_ CDependencyObject* source,
            _In_ const CDependencyProperty* sourceProperty,
            _In_ CDependencyObject* target,
            _In_ const CDependencyProperty* targetProperty);

    // IDPChangedEventHandler
        IFACEMETHODIMP Invoke(
            _In_ xaml::IDependencyObject* pSender,
            _In_ const CDependencyProperty* pDP) override;

    protected:
        // Supports the IDPChangedEventHandler interface.
        HRESULT QueryInterfaceImpl(_In_ REFIID riid, _Out_ void** ppObject) override;
    };

}
