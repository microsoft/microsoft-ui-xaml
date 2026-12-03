// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.
#pragma once

#include "ListAndTemplateTests.g.h"

namespace winrt::BindTestbed::implementation
{
    struct ListAndTemplateTests : ListAndTemplateTestsT<ListAndTemplateTests>
    {
        ListAndTemplateTests();

        BindTestbed::MyInfo ReentrantValue() { return reentrantValue; }
        void ReentrantValue(BindTestbed::MyInfo const& value) { reentrantValue = value; }
        wfc::IObservableMap<hstring, hstring> ReentrantMap() { return reentrantMap; }
        void ReentrantMap(wfc::IObservableMap<hstring, hstring> const& value) { reentrantMap = value; }

        BindTestbedModel::DataModel Model() { return model; }
        void Model(BindTestbedModel::DataModel value) { model = value; }

        BindTestbedModel::DOModel DOModel() { return domodel; }
        void DOModel(BindTestbedModel::DOModel value) { domodel = value; }

        wfc::IObservableVector<BindTestbedModel::IEmployee> Employees() { return employees; }
        void Employees(wfc::IObservableVector<BindTestbedModel::IEmployee> value) { employees = value; }

        wfc::IObservableVector<hstring> AllFirstNames() { return allFirstNames; }
        void AllFirstNames(wfc::IObservableVector<hstring> value) { allFirstNames = value; }

        wfc::IObservableVector<hstring> AllLastNames() { return allLastNames; }
        void AllLastNames(wfc::IObservableVector<hstring> value) { allLastNames = value; }

        IInspectable SomeButtonContent() { return someButton().Content(); }
        void SomeButtonContent(IInspectable value) { someButton().Content(value); }

        void UpdateValuesClick(IInspectable const&, wux::RoutedEventArgs const&);
        void ResetValuesClick(IInspectable const&, wux::RoutedEventArgs const&);

    private:
        BindTestbed::MyInfo reentrantValue{ nullptr };
        wfc::IObservableMap<hstring, hstring> reentrantMap{ nullptr };
        wfc::IObservableVector<BindTestbedModel::IEmployee> employees = nullptr;
        wfc::IObservableVector<hstring> allFirstNames = nullptr;
        wfc::IObservableVector<hstring> allLastNames = nullptr;
        BindTestbedModel::DataModel model = nullptr;
        BindTestbedModel::DOModel domodel = nullptr;
    };
}

namespace winrt::BindTestbed::factory_implementation
{
    struct ListAndTemplateTests : ListAndTemplateTestsT<ListAndTemplateTests, implementation::ListAndTemplateTests>
    {
    };
}
