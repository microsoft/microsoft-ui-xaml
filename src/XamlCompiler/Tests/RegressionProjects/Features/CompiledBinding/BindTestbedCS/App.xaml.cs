// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.
using System;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Navigation;

using BindTestbedModel;

// To learn more about WinUI, the WinUI project structure,
// and more about our project templates, see: http://aka.ms/winui-project-info.

namespace BindTestbed
{
    /// <summary>
    /// Provides application-specific behavior to supplement the default Application class.
    /// </summary>
    public partial class App : Application
    {
        private static readonly bool IsStructBindingTestMode =
            Array.IndexOf(Environment.GetCommandLineArgs(), "--test-struct-bindings") >= 0;

        /// <summary>
        /// Initializes the singleton application object.  This is the first line of authored code
        /// executed, and as such is the logical equivalent of main() or WinMain().
        /// </summary>
        public App()
        {
            if (!IsStructBindingTestMode)
            {
                this.InitializeComponent();
            }
        }

        /// <summary>
        /// Invoked when the application is launched.
        /// </summary>
        /// <param name="args">Details about the launch request and process.</param>
        protected override void OnLaunched(Microsoft.UI.Xaml.LaunchActivatedEventArgs args)
        {
            if (IsStructBindingTestMode)
            {
                try
                {
                    new TwoWayStructTests().RunTests();
                    Console.WriteLine("C# two-way struct binding tests passed.");
                }
                catch (Exception error)
                {
                    Console.Error.WriteLine(error);
                    Environment.ExitCode = 1;
                }
                Exit();
                return;
            }
            Frame rootFrame = new Frame();
            rootFrame.NavigationFailed += OnNavigationFailed;
            m_window = new Window();
            m_window.Content = rootFrame;
            rootFrame.Navigate(typeof(MainPage), args.Arguments);
            m_window.Activate();
        }

        /// <summary>
        /// Invoked when Navigation to a certain page fails
        /// </summary>
        /// <param name="sender">The Frame which failed navigation</param>
        /// <param name="e">Details about the navigation failure</param>
        void OnNavigationFailed(object sender, NavigationFailedEventArgs e)
        {
            throw new Exception("Failed to load Page " + e.SourcePageType.FullName);
        }

        private Window m_window;
        internal static DataModel Model = IsStructBindingTestMode ? null : new DataModel();
        internal static DOModel DOModel = IsStructBindingTestMode ? null : new DOModel();
        internal static LanguageSpecific LanguageModel = IsStructBindingTestMode ? null : new LanguageSpecific();
    }
}
