// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.

#pragma once

#include "MainWindow.g.h"

namespace winrt::InkLabCpp::implementation
{
    using namespace winrt::Microsoft::UI::Xaml;
    using namespace winrt::Microsoft::UI::Xaml::Controls;
    using winrt::Windows::Foundation::IAsyncAction;
    using winrt::Windows::Foundation::IInspectable;
    using winrt::Windows::Foundation::Point;
    using winrt::Windows::Foundation::Rect;
    using PointerArgs = winrt::Microsoft::UI::Xaml::Input::PointerRoutedEventArgs;

    // Mirrors InkLab\MainWindow.*.cs: one .cpp per group of scenarios, the self-test in SelfTest.cpp.
    struct MainWindow : MainWindowT<MainWindow>
    {
        MainWindow();

        // Core
        void OnRootLoaded(IInspectable const&, RoutedEventArgs const&);
        void OnRelaunch(IInspectable const&, RoutedEventArgs const&);
        winrt::fire_and_forget OnRunSelfTest(IInspectable, RoutedEventArgs);

        // 1. DPI
        void OnAddReferenceStroke(IInspectable const&, RoutedEventArgs const&);
        void OnClearDpi(IInspectable const&, RoutedEventArgs const&);

        // 2. Custom drying
        void OnClearDry(IInspectable const&, RoutedEventArgs const&);

        // 3. Save / load
        void OnAddSaveStroke(IInspectable const&, RoutedEventArgs const&);
        winrt::fire_and_forget OnSave(IInspectable, RoutedEventArgs);
        winrt::fire_and_forget OnSaveGif(IInspectable, RoutedEventArgs);
        winrt::fire_and_forget OnLoad(IInspectable, RoutedEventArgs);
        void OnSaveLoopToggled(IInspectable const&, RoutedEventArgs const&);
        void OnClearSave(IInspectable const&, RoutedEventArgs const&);
        winrt::fire_and_forget OnSaveFile(IInspectable, RoutedEventArgs);
        winrt::fire_and_forget OnSaveFileGif(IInspectable, RoutedEventArgs);
        winrt::fire_and_forget OnOpenFile(IInspectable, RoutedEventArgs);

        // 4. Lifetime
        void OnCreateCanvas(IInspectable const&, RoutedEventArgs const&);
        void OnMoveCanvas(IInspectable const&, RoutedEventArgs const&);
        void OnMoveToSecondWindow(IInspectable const&, RoutedEventArgs const&);
        void OnRemoveCanvas(IInspectable const&, RoutedEventArgs const&);
        winrt::fire_and_forget OnStress(IInspectable, RoutedEventArgs);
        winrt::fire_and_forget OnUseOrphanPresenter(IInspectable, RoutedEventArgs);
        winrt::fire_and_forget OnReloadCanvas(IInspectable, RoutedEventArgs);
        void OnCollapseCanvas(IInspectable const&, RoutedEventArgs const&);
        void OnNewInkWindow(IInspectable const&, RoutedEventArgs const&);

        // 5. Toolbar
        void OnInitialControlsChanged(IInspectable const&, SelectionChangedEventArgs const&);
        void OnFlyoutPlacementChanged(IInspectable const&, SelectionChangedEventArgs const&);
        void OnOrientationToggled(IInspectable const&, RoutedEventArgs const&);
        void OnClearAllVisibleChanged(IInspectable const&, RoutedEventArgs const&);
        void OnToolbarTargetChanged(IInspectable const&, SelectionChangedEventArgs const&);
        void OnAddCustomPen(IInspectable const&, RoutedEventArgs const&);
        void OnAddCustomTool(IInspectable const&, RoutedEventArgs const&);
        void OnAddCustomToggle(IInspectable const&, RoutedEventArgs const&);
        void OnAddRulerToggle(IInspectable const&, RoutedEventArgs const&);
        void OnToggleStencilRuler(IInspectable const&, RoutedEventArgs const&);
        void OnToggleStencilProtractor(IInspectable const&, RoutedEventArgs const&);
        void OnToggleRulerButton(IInspectable const&, RoutedEventArgs const&);
        void OnSelectPencil(IInspectable const&, RoutedEventArgs const&);
        void OnDumpToolbar(IInspectable const&, RoutedEventArgs const&);

        // 6. Input
        void OnInputDevicesChanged(IInspectable const&, RoutedEventArgs const&);
        void OnInputEnabledChanged(IInspectable const&, RoutedEventArgs const&);
        void OnInputConfigChanged(IInspectable const&, RoutedEventArgs const&);
        void OnModeChanged(IInspectable const&, SelectionChangedEventArgs const&);
        void OnRightDragChanged(IInspectable const&, SelectionChangedEventArgs const&);
        void OnHighContrastChanged(IInspectable const&, SelectionChangedEventArgs const&);
        void OnSetPredefinedConfiguration(IInspectable const&, RoutedEventArgs const&);
        void OnClearInput(IInspectable const&, RoutedEventArgs const&);
        void OnFlattenWetChanged(IInspectable const&, RoutedEventArgs const&);

        // 7. Drawing attributes
        void OnApplyAttributes(IInspectable const&, RoutedEventArgs const&);
        void OnReadAttributes(IInspectable const&, RoutedEventArgs const&);
        void OnClearAttr(IInspectable const&, RoutedEventArgs const&);

        // 8. Selection
        void OnLassoToggle(IInspectable const&, RoutedEventArgs const&);
        void OnLassoPressed(IInspectable const&, PointerArgs const&);
        void OnLassoMoved(IInspectable const&, PointerArgs const&);
        void OnLassoReleased(IInspectable const&, PointerArgs const&);
        void OnSelectAll(IInspectable const&, RoutedEventArgs const&);
        void OnSelectWithLine(IInspectable const&, RoutedEventArgs const&);
        void OnMoveSelected(IInspectable const&, RoutedEventArgs const&);
        void OnDeleteSelected(IInspectable const&, RoutedEventArgs const&);
        void OnCopy(IInspectable const&, RoutedEventArgs const&);
        void OnPaste(IInspectable const&, RoutedEventArgs const&);
        void OnAddOne(IInspectable const&, RoutedEventArgs const&);
        void OnStress500(IInspectable const&, RoutedEventArgs const&);
        void OnGetById(IInspectable const&, RoutedEventArgs const&);
        void OnClearSel(IInspectable const&, RoutedEventArgs const&);
        void OnCanvasSizeChanged(IInspectable const&, SelectionChangedEventArgs const&);

        // 9. Two surfaces
        void OnOverlayChanged(IInspectable const&, RoutedEventArgs const&);
        void OnCustomDryBChanged(IInspectable const&, RoutedEventArgs const&);
        void OnClearSurfaces(IInspectable const&, RoutedEventArgs const&);

        // 10. Accessibility
        void OnRunA11yReport(IInspectable const&, RoutedEventArgs const&);

        // 11. Parity
        winrt::fire_and_forget OnRunAllParity(IInspectable, RoutedEventArgs);
        winrt::fire_and_forget OnParitySaveProgress(IInspectable, RoutedEventArgs) { co_await ParitySaveProgress(); }
        winrt::fire_and_forget OnParityLoadProgress(IInspectable, RoutedEventArgs) { co_await ParityLoadProgress(); }
        winrt::fire_and_forget OnParityStandalone(IInspectable, RoutedEventArgs) { co_await ParityStandalone(); }
        winrt::fire_and_forget OnParityRecognition(IInspectable, RoutedEventArgs) { co_await ParityRecognition(); }
        winrt::fire_and_forget OnParityAssign(IInspectable, RoutedEventArgs) { co_await ParityAssign(); }
        winrt::fire_and_forget OnParityShare(IInspectable, RoutedEventArgs) { co_await ParityShare(); }
        winrt::fire_and_forget OnParityHaptics(IInspectable, RoutedEventArgs) { co_await ParityHaptics(); }
        winrt::fire_and_forget OnParityRuler(IInspectable, RoutedEventArgs) { co_await ParityRuler(); }
        winrt::fire_and_forget OnParityProtractor(IInspectable, RoutedEventArgs) { co_await ParityProtractor(); }
        winrt::fire_and_forget OnParityStencilTypes(IInspectable, RoutedEventArgs) { co_await ParityStencilTypes(); }
        winrt::fire_and_forget OnParityRulerButton(IInspectable, RoutedEventArgs) { co_await ParityRulerButton(); }
        winrt::fire_and_forget OnParityStencilArgs(IInspectable, RoutedEventArgs) { co_await ParityStencilArgs(); }
        winrt::fire_and_forget OnParityRetarget(IInspectable, RoutedEventArgs) { co_await ParityRetarget(); }
        winrt::fire_and_forget OnParityHighContrast(IInspectable, RoutedEventArgs) { co_await ParityHighContrast(); }

    private:
        // Core (MainWindow.xaml.cpp)
        bool m_ready{ false };
        winrt::Microsoft::UI::Dispatching::DispatcherQueue m_dispatcher{ nullptr };
        void UpdateScaleText();
        void Log(std::wstring const& message);
        void Report(std::wstring const& id, wchar_t const* status, std::wstring const& detail);
        void Verdict(std::wstring const& id, bool ok, std::wstring const& detail);
        void NotAvailable(std::wstring const& id, std::wstring const& detail);
        // Call only from a catch block: reports the in-flight exception as a FAIL.
        void Threw(std::wstring const& id, std::wstring const& what = L"");
        static InkCanvas NewCanvas();
        static IAsyncAction Wait(int milliseconds);
        static IAsyncAction WaitLoaded(FrameworkElement element, int settleMs = 150);
        static winrt::Windows::UI::Input::Inking::InkStroke MakeLine(InkPresenter const& presenter, double x0, double y0, double x1, double y1);

        // 1. DPI
        void SetUpDpiScenario();
        Point CursorInDpiCanvas();

        // 2. Custom drying
        struct DryLine
        {
            winrt::Microsoft::UI::Xaml::Shapes::Polyline Line{ nullptr };
            Rect Bounds{};
        };
        InkSynchronizer m_synchronizer{ nullptr };
        std::vector<DryLine> m_dryLines;
        void SetUpCustomDryScenario();
        winrt::fire_and_forget OnDryStrokesCollected(InkPresenter sender, InkStrokesCollectedEventArgs args);
        void EraseAt(Point point);
        void OnDryToolChanged(InkToolbar const& sender, IInspectable const& args);

        // 3. Save / load
        std::vector<uint8_t> m_saved;
        bool m_hasSaved{ false };
        uint32_t m_savedCount{ 0 };
        bool m_saveInProgress{ false };
        winrt::Microsoft::UI::Dispatching::DispatcherQueueTimer m_saveTimer{ nullptr };
        winrt::event_token m_saveTick{};
        static std::wstring SaveFilePath(bool gif);
        IAsyncAction SaveAsync(bool gif);
        IAsyncAction SaveToFileAsync(bool gif);
        void InitPicker(IInspectable const& picker);

        // 4. Lifetime
        InkCanvas m_lifetimeCanvas{ nullptr };
        winrt::Microsoft::UI::Xaml::Window m_secondWindow{ nullptr };
        std::vector<winrt::Microsoft::UI::Xaml::Window> m_inkWindows;
        std::wstring DescribeHost();
        void DetachLifetimeCanvas();
        winrt::Microsoft::UI::Xaml::Window OpenInkWindow();

        // 5. Toolbar
        InkToolbar m_toolbar{ nullptr };
        int m_customButtons{ 0 };
        void SetUpToolbarScenario();
        void BuildToolbar();
        void ApplyClearAllVisible();
        void ApplyToolbarTarget();
        InkToolbarStencilButton StencilButton();
        void ToggleStencil(InkToolbarStencilKind kind);

        // 6. Input
        CoreWetStrokeUpdateSource m_wetSource{ nullptr };
        winrt::event_token m_wetTokens[5]{};
        int m_strokeContinued{ 0 };
        int m_unprocessedMoves{ 0 };
        // Written on the ink thread by the wet-stroke handlers, read on the UI thread.
        std::atomic<int> m_wetEvents{ 0 };
        std::atomic<float> m_wetY{ 0 };
        void SetUpInputScenario();
        void LogInput(std::wstring const& message);
        void Flatten(winrt::Windows::UI::Input::Inking::Core::CoreWetStrokeUpdateEventArgs const& args);

        // 7. Drawing attributes
        winrt::Windows::UI::Input::Inking::InkDrawingAttributes BuildAttributes();
        static std::wstring Describe(winrt::Windows::UI::Input::Inking::InkDrawingAttributes const& a);

        // 8. Selection
        std::mt19937 m_random{ 1 };
        std::vector<Point> m_lassoPoints;
        bool m_lassoActive{ false };
        bool m_fitToWindow{ false };
        void SetUpSelectionScenario();
        InkStrokeContainer SelContainer();
        uint32_t SelectedCount();
        void ShowSelection(Rect rect, std::wstring const& what);
        static std::vector<Point> RectLoop(Rect b, double pad);
        winrt::Windows::UI::Input::Inking::InkStroke BuildWave(double x, double y, int points);
        void FitCanvasToWindow();
        double NextDouble();

        // 9. Two surfaces
        InkSynchronizer m_synchronizerB{ nullptr };
        void SetUpSurfacesScenario();

        // 10. Accessibility
        struct A11yResult
        {
            std::wstring Report;
            int Problems{ 0 };
            int Peers{ 0 };
        };
        std::vector<FrameworkElement> A11yElements();
        A11yResult BuildA11yReport();

        // 11. Parity (MainWindow.Parity.cpp). The checks run against these; the self-test points them at its own.
        InkCanvas m_pA{ nullptr };
        InkCanvas m_pB{ nullptr };
        InkToolbar m_pToolbar{ nullptr };
        InkToolbarRulerButton m_pRulerButton{ nullptr };
        int m_rulerButtonEvents{ 0 };
        void SetUpParityScenario();
        void UseParityTabTargets();
        void HookParityToolbar(InkToolbar const& toolbar);
#ifdef INK_STENCIL_PARITY
        void OnParityRulerButtonCheckedChanged(InkToolbar const& sender, IInspectable const& args);
#endif
        IAsyncAction ParitySaveProgress();
        IAsyncAction ParityLoadProgress();
        IAsyncAction ParityStandalone();
        IAsyncAction ParityRecognition();
        IAsyncAction ParityAssign();
        IAsyncAction ParityShare();
        IAsyncAction ParityHaptics();
        IAsyncAction ParityRuler();
        IAsyncAction ParityProtractor();
        IAsyncAction ParityStencilTypes();
        IAsyncAction ParityRulerButton();
        IAsyncAction ParityStencilArgs();
        IAsyncAction ParityRetarget();
        IAsyncAction ParityHighContrast();
        IAsyncAction RunAllParity();

        // Self-test (SelfTest.cpp)
        FILE* m_selfTestFile{ nullptr };
        bool m_selfTestRunning{ false };
        int m_pass{ 0 };
        int m_fail{ 0 };
        int m_skip{ 0 };
        void SelfTestRecord(wchar_t const* status, std::wstring const& line);
        IAsyncAction RunSelfTestAsync(bool exitWhenDone);
        IAsyncAction RunSelfTestChecksAsync();
        IAsyncAction RunToolbarSelfTestsAsync(InkCanvas a, InkCanvas b);
        IAsyncAction RunLifetimeSelfTestsAsync();
        InkToolbar NewSelfTestToolbar(InkToolbarInitialControls controls = InkToolbarInitialControls::All);
    };
}

namespace winrt::InkLabCpp::factory_implementation
{
    struct MainWindow : MainWindowT<MainWindow, implementation::MainWindow>
    {
    };
}
