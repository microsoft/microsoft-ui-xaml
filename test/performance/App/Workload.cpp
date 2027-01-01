// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.

#include "pch.h"
#include "Workload.h"
#include <algorithm>
#include <coroutine>

using namespace winrt;
using namespace winrt::Windows::Foundation;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Controls;
using namespace winrt::Microsoft::UI::Xaml::Media;

namespace perf
{
    namespace
    {
        struct NextRenderingCallback
        {
            winrt::event_token token{};
            bool await_ready() const noexcept { return false; }
            void await_suspend(std::coroutine_handle<> continuation)
            {
                token = CompositionTarget::Rendering([this, continuation](auto const&, auto const&)
                {
                    CompositionTarget::Rendering(token);
                    token = {};
                    continuation.resume();
                });
            }
            void await_resume() const noexcept {}
        };

        TreeViewNode MakeNode(const std::wstring& name)
        {
            TreeViewNode node;
            node.Content(box_value(hstring(name)));
            return node;
        }

        std::vector<TreeViewNode> MakeEntries(const wchar_t* prefix, int count)
        {
            std::vector<TreeViewNode> entries;
            entries.reserve(count);
            for (int i = 0; i < count; ++i)
            {
                entries.push_back(MakeNode(prefix + std::to_wstring(i)));
            }
            return entries;
        }

        ListView FindList(const DependencyObject& parent)
        {
            if (auto element = parent.try_as<FrameworkElement>();
                element && element.Name() == L"ListControl")
            {
                return element.as<ListView>();
            }
            for (int i = 0; i < VisualTreeHelper::GetChildrenCount(parent); ++i)
            {
                if (auto found = FindList(VisualTreeHelper::GetChild(parent, i)))
                {
                    return found;
                }
            }
            return nullptr;
        }

        struct Fixture
        {
            TreeViewNode before{ MakeNode(L"Projects") };
            TreeViewNode target{ MakeNode(L"Working folder") };
            TreeViewNode after{ MakeNode(L"Reports") };
            std::vector<TreeViewNode> beforeEntries{ MakeEntries(L"Project ", 50) };
            std::vector<TreeViewNode> entries;
            std::vector<TreeViewNode> afterEntries{ MakeEntries(L"Report ", 50) };
            bool expanded{};

            std::vector<TreeViewNode> ExpectedRows() const
            {
                std::vector<TreeViewNode> rows{ before };
                rows.insert(rows.end(), beforeEntries.begin(), beforeEntries.end());
                rows.push_back(target);
                if (expanded) { rows.insert(rows.end(), entries.begin(), entries.end()); }
                rows.push_back(after);
                rows.insert(rows.end(), afterEntries.begin(), afterEntries.end());
                return rows;
            }
        };

        template <typename Mutation>
        IAsyncOperation<bool> RunAction(TreeView tree, ListView list, const LaunchOptions& options,
            int32_t id, std::wstring name, std::vector<TreeViewNode> expected,
            TreeViewNode selected, Mutation mutation)
        {
            ActionResult result;
            result.Id = id;
            result.Name = std::move(name);
            result.ExpectedRows = static_cast<int64_t>(expected.size());
            WriteActionStart(options, id, result.Name);
            result.StartQpc = QpcNow();
            mutation();
            result.StopQpc = QpcNow();
            tree.UpdateLayout();
            result.LayoutStopQpc = QpcNow();
            co_await NextRenderingCallback{};
            result.FrameQpc = QpcNow();

            auto items = list.Items();
            result.ActualRows = items.Size();
            result.OrderCorrect = result.ActualRows == result.ExpectedRows;
            if (result.OrderCorrect)
            {
                for (uint32_t i = 0; i < items.Size(); ++i)
                {
                    if (items.GetAt(i).try_as<TreeViewNode>() != expected[i])
                    {
                        result.OrderCorrect = false;
                        break;
                    }
                }
            }
            result.SelectionCorrect = tree.SelectedNode() == selected;
            result.Succeeded = result.OrderCorrect && result.SelectionCorrect;
            WriteActionStop(options, result);
            co_return result.Succeeded;
        }
    }

    IAsyncOperation<bool> RunScenarioAsync(TreeView tree, LaunchOptions options)
    {
        WritePhase(options, L"Setup");
        tree.RequestedTheme(ElementTheme::Light);
        tree.SelectionMode(TreeViewSelectionMode::Single);
        Fixture fixture;
        fixture.expanded = options.Scenario != L"BrowseWorkspace";
        if (options.Scenario == L"BrowseWorkspace")
        {
            fixture.entries = MakeEntries(L"Source file ", 2000);
        }
        else if (options.Scenario == L"RefreshFolder")
        {
            fixture.entries = MakeEntries(L"Live entry ", 500);
        }
        for (const auto& entry : fixture.beforeEntries) { fixture.before.Children().Append(entry); }
        for (const auto& entry : fixture.entries) { fixture.target.Children().Append(entry); }
        for (const auto& entry : fixture.afterEntries) { fixture.after.Children().Append(entry); }
        fixture.before.IsExpanded(true);
        fixture.after.IsExpanded(true);
        fixture.target.HasUnrealizedChildren(options.Scenario == L"LoadFolder");
        fixture.target.IsExpanded(fixture.expanded);
        tree.RootNodes().Append(fixture.before);
        tree.RootNodes().Append(fixture.target);
        tree.RootNodes().Append(fixture.after);
        TreeViewNode selected = options.Scenario == L"RefreshFolder" ?
            fixture.entries.at(250) : fixture.beforeEntries.at(0);
        tree.SelectedNode(selected);
        tree.ApplyTemplate();
        tree.UpdateLayout();
        co_await NextRenderingCallback{};
        auto list = FindList(tree);
        if (!list) { throw hresult_error(E_FAIL, L"TreeView did not create its row list."); }

        WritePhase(options, L"Warmup");
        if (options.Scenario == L"BrowseWorkspace")
        {
            fixture.target.IsExpanded(true);
            tree.UpdateLayout();
            co_await NextRenderingCallback{};
            fixture.target.IsExpanded(false);
            tree.UpdateLayout();
        }
        co_await NextRenderingCallback{};
        WriteFrameworkModules(options);
        WritePhase(options, L"Measure");
        WriteScenarioStart(options, QpcNow());
        bool succeeded = true;

        if (options.Scenario == L"BrowseWorkspace")
        {
            fixture.expanded = true;
            succeeded &= co_await RunAction(tree, list, options, 1, L"ExpandFolder",
                fixture.ExpectedRows(), selected, [&] { fixture.target.IsExpanded(true); });
            fixture.expanded = false;
            succeeded &= co_await RunAction(tree, list, options, 2, L"CollapseFolder",
                fixture.ExpectedRows(), selected, [&] { fixture.target.IsExpanded(false); });
        }
        else if (options.Scenario == L"LoadFolder")
        {
            for (int batch = 0; batch < 3; ++batch)
            {
                auto prefix = L"Batch " + std::to_wstring(batch + 1) + L" file ";
                auto incoming = MakeEntries(prefix.c_str(), 100);
                fixture.entries.insert(fixture.entries.end(), incoming.begin(), incoming.end());
                succeeded &= co_await RunAction(tree, list, options, batch + 1,
                    L"PopulateBatch" + std::to_wstring(batch + 1), fixture.ExpectedRows(), selected,
                    [&]
                    {
                        for (const auto& entry : incoming) { fixture.target.Children().Append(entry); }
                        if (batch == 2) { fixture.target.HasUnrealizedChildren(false); }
                    });
            }
        }
        else
        {
            auto incoming = MakeEntries(L"Added entry ", 50);
            fixture.entries.insert(fixture.entries.begin() + 10, incoming.begin(), incoming.end());
            succeeded &= co_await RunAction(tree, list, options, 1, L"InsertEntries",
                fixture.ExpectedRows(), selected, [&]
                {
                    for (uint32_t i = 0; i < incoming.size(); ++i)
                    {
                        fixture.target.Children().InsertAt(10 + i, incoming[i]);
                    }
                });
            fixture.entries.erase(fixture.entries.end() - 25, fixture.entries.end());
            succeeded &= co_await RunAction(tree, list, options, 2, L"RemoveEntries",
                fixture.ExpectedRows(), selected, [&]
                {
                    for (int i = 0; i < 25; ++i)
                    {
                        auto children = fixture.target.Children();
                        children.RemoveAt(children.Size() - 1);
                    }
                });
            auto replacements = MakeEntries(L"Updated entry ", 20);
            std::copy(replacements.begin(), replacements.end(), fixture.entries.begin());
            succeeded &= co_await RunAction(tree, list, options, 3, L"ReplaceEntries",
                fixture.ExpectedRows(), selected, [&]
                {
                    for (uint32_t i = 0; i < replacements.size(); ++i)
                    {
                        fixture.target.Children().SetAt(i, replacements[i]);
                    }
                });
        }

        WriteScenarioStop(options, QpcNow(), succeeded);
        WritePhase(options, L"Cleanup");
        co_return succeeded;
    }
}
