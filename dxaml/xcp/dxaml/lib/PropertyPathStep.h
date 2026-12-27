// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace DirectUI
{
class BindingExpression;
class PropertyPathListener;

class PropertyPathStep : public ctl::WeakReferenceSource
{

public:

    _Check_return_ HRESULT Initialize(PropertyPathListener *pListener);
    using ctl::WeakReferenceSource::Initialize;

    ~PropertyPathStep() override;

    void SetNext(_In_ PropertyPathStep* const pNextStep)
    {
        SetPtrValue(m_tpNext, pNextStep);
    }

    PropertyPathStep* GetNextStep() const
    {
        return m_tpNext.Get(); 
    }

    virtual _Check_return_ HRESULT ReConnect(_In_ IInspectable *pSource) = 0;

    virtual _Check_return_ HRESULT GetValue(_Outptr_ IInspectable **ppValue) = 0;
    virtual _Check_return_ HRESULT SetValue(_In_  IInspectable *pValue) = 0;
    virtual _Check_return_ HRESULT GetSourceType(_Outptr_ const CClassInfo **ppType) = 0;
    virtual bool IsConnected() = 0;

    virtual _Check_return_ HRESULT GetType(_Outptr_ const CClassInfo **ppType) = 0;

    // The object that this step reads from, or null, and the name of the property it reads. The name is empty when the
    // step is the object itself.
    virtual _Check_return_ HRESULT GetSource(_Outptr_result_maybenull_ IInspectable **ppSource) = 0;
    virtual _Check_return_ HRESULT GetSourcePropertyName(_Out_ std::wstring *pName) = 0;

    // Changes whenever the step may have been connected to a different source. Never 0 once a source has been set.
    UINT32 GetSourceVersion() const { return m_sourceVersion; }

    virtual WCHAR *DebugGetPropertyName() { return nullptr; }

protected:

    virtual void Disconnect();
    virtual void DisconnectCurrentItem() { }
    virtual _Check_return_ HRESULT CollectionViewCurrentChanged() { return E_NOTIMPL; }

    
    _Check_return_ HRESULT AddCurrentChangedEventHandler();

    // This method is safe to be called from the destructor
    _Check_return_ HRESULT SafeRemoveCurrentChangedEventHandler();

    _Check_return_ HRESULT RaiseSourceChanged();

    void UpdateSourceVersion() { ++m_sourceVersion; }

    // ppSource receives pSource, or what it refers to if it is a weak reference.
    static void ResolveSource(_In_opt_ IInspectable *pSource, _Outptr_result_maybenull_ IInspectable **ppSource);

protected:

    TrackerPtr<PropertyPathStep> m_tpNext;
    ctl::WeakRefPtr m_spListener; 
    
    ctl::EventPtr<CurrentChangedEventCallback> m_epCurrentChangedHandler;
    TrackerPtr<xaml_data::ICollectionView> m_tpSourceAsCV;

private:
    UINT32 m_sourceVersion = 0;
};

}
