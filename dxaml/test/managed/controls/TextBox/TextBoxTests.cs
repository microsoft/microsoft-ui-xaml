// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.
using System;

using WEX.Logging.Interop;
using WEX.TestExecution;
using WEX.TestExecution.Markup;

using Private.Infrastructure;
using Microsoft.UI.Xaml.Tests.Common;
using XamlMedia = Microsoft.UI.Xaml.Media;

using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Documents;
using Microsoft.UI.Xaml.Input;
using Windows.Foundation;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI;
using VirtualKey = Windows.System.VirtualKey;

namespace Microsoft.UI.Xaml.Tests.Controls
{
    [TestClass]
    public class TextBoxTests : XamlTestsBase
    {
        [ClassInitialize]
        [TestProperty("BinaryUnderTest", "Microsoft.UI.Xaml.dll")]
        [TestProperty("RunAs", "UAP")]
        [TestProperty("UAP:Praid", "XamlManagedTAEFTests")]
        [TestProperty("Classification", "Integration")]
        public static void Setup(TestContext context)
        {
            AssemblySetup.CommonTestClassSetup();
        }

        [ClassCleanup]
        public void ClassCleanup()
        {
            base.CommonClassCleanup();
        }

        [TestMethod]
        [TestProperty("Description", "Down bubbles when it leaves a single-line TextBox unchanged at the start")]
        public void DownAtStartOfSingleLineTextBoxBubbles()
        {
            using var downReceived = new global::System.Threading.AutoResetEvent(false);
            using var upReceived = new global::System.Threading.AutoResetEvent(false);
            TextBox textBox = null;
            int normalDown = 0;
            int parentDown = 0;
            int allDown = 0;
            int keyUp = 0;
            bool handled = true;
            bool interceptPreview = false;

            UIExecutor.Execute(() =>
            {
                var panel = new StackPanel();
                textBox = new TextBox { Text = "Hello, World!", Width = 200, Height = 50 };
                panel.Children.Add(textBox);
                panel.Children.Add(new Button { Content = "Next focus target" });
                textBox.KeyDown += (_, args) =>
                {
                    if (args.Key == VirtualKey.Down) normalDown++;
                };
                panel.KeyDown += (_, args) =>
                {
                    if (args.Key == VirtualKey.Down) parentDown++;
                };
                textBox.AddHandler(UIElement.KeyDownEvent, new KeyEventHandler((_, args) =>
                {
                    if (args.Key == VirtualKey.Down)
                    {
                        allDown++;
                        handled = args.Handled;
                        downReceived.Set();
                    }
                }), true);
                textBox.KeyUp += (_, args) =>
                {
                    if (args.Key == VirtualKey.Down) keyUp++;
                };
                textBox.AddHandler(UIElement.KeyUpEvent, new KeyEventHandler((_, args) =>
                {
                    if (args.Key == VirtualKey.Down) upReceived.Set();
                }), true);
                textBox.PreviewKeyDown += (_, args) =>
                {
                    if (interceptPreview && args.Key == VirtualKey.Down) args.Handled = true;
                };
                TestServices.WindowHelper.WindowContent = panel;
            });
            TestServices.WindowHelper.WaitForIdle();
            FocusHelper.EnsureFocus(textBox, FocusState.Keyboard);

            foreach (string preparation in new[] { "", "$d$_home#$u$_home", "$d$_left#$u$_left" })
            {
                UIExecutor.Execute(() => textBox.Select(preparation.Length == 0 ? 0 : 1, 0));
                if (preparation.Length != 0) TestServices.KeyboardHelper.PressKeySequence(preparation);
                TestServices.WindowHelper.WaitForIdle();

                for (int repeat = 0; repeat < 2; repeat++)
                {
                    UIExecutor.Execute(() => normalDown = parentDown = allDown = keyUp = 0);
                    TestServices.KeyboardHelper.PressKeySequence("$d$_down#$u$_down");
                    Verify.IsTrue(downReceived.WaitOne(5000), "Handled-events-too Down was delivered");
                    Verify.IsTrue(upReceived.WaitOne(5000), "Down KeyUp was delivered");
                    TestServices.WindowHelper.WaitForIdle();
                    UIExecutor.Execute(() =>
                    {
                        Verify.AreEqual(1, normalDown);
                        Verify.AreEqual(1, parentDown);
                        Verify.AreEqual(1, allDown);
                        Verify.AreEqual(1, keyUp);
                        Verify.IsFalse(handled);
                        Verify.AreEqual(0, textBox.SelectionStart);
                        Verify.AreEqual(0, textBox.SelectionLength);
                        Verify.AreEqual(FocusState.Keyboard, textBox.FocusState);
                    });
                }
            }

            UIExecutor.Execute(() =>
            {
                interceptPreview = true;
                normalDown = parentDown = 0;
            });
            TestServices.KeyboardHelper.PressKeySequence("$d$_down#$u$_down");
            Verify.IsTrue(downReceived.WaitOne(5000), "Handled-events-too Down was delivered");
            Verify.IsTrue(upReceived.WaitOne(5000), "Down KeyUp was delivered");
            TestServices.WindowHelper.WaitForIdle();
            UIExecutor.Execute(() =>
            {
                Verify.AreEqual(0, normalDown);
                Verify.AreEqual(0, parentDown);
                Verify.AreEqual(0, textBox.SelectionStart);
                Verify.AreEqual(0, textBox.SelectionLength);
            });
        }

        [TestMethod]
        [TestProperty("Description", "Down preserves navigation and unhandled boundary behavior outside the single-line start case")]
        public void DownPreservesNavigationAndBoundaryBehavior()
        {
            var cases = new[]
            {
                new { Name = "Caret inside single-line text", Text = "Hello, World!", Multiline = false, Start = 1, Length = 0, ExpectedStart = 13, ExpectedHandled = true },
                new { Name = "Selection at single-line start", Text = "Hello, World!", Multiline = false, Start = 0, Length = 5, ExpectedStart = 13, ExpectedHandled = true },
                new { Name = "Caret at multiline start", Text = "First line\rSecond line", Multiline = true, Start = 0, Length = 0, ExpectedStart = 11, ExpectedHandled = true },
                new { Name = "Empty single-line text", Text = "", Multiline = false, Start = 0, Length = 0, ExpectedStart = 0, ExpectedHandled = false },
                new { Name = "Caret at single-line end", Text = "Hello, World!", Multiline = false, Start = 13, Length = 0, ExpectedStart = 13, ExpectedHandled = false }
            };

            foreach (var testCase in cases)
            {
                Log.Comment(testCase.Name);
                using var downReceived = new global::System.Threading.AutoResetEvent(false);
                using var upReceived = new global::System.Threading.AutoResetEvent(false);
                TextBox textBox = null;
                int normalDown = 0;
                int allDown = 0;
                bool handled = !testCase.ExpectedHandled;

                UIExecutor.Execute(() =>
                {
                    var panel = new StackPanel();
                    textBox = new TextBox
                    {
                        AcceptsReturn = testCase.Multiline,
                        TextWrapping = TextWrapping.NoWrap,
                        Width = 200,
                        Height = testCase.Multiline ? 120 : 80
                    };
                    // Set multiline mode before assigning text so the line break is preserved.
                    textBox.Text = testCase.Text;
                    panel.Children.Add(textBox);
                    panel.Children.Add(new Button { Content = "Next focus target" });
                    textBox.KeyDown += (_, args) =>
                    {
                        if (args.Key == VirtualKey.Down) normalDown++;
                    };
                    textBox.AddHandler(UIElement.KeyDownEvent, new KeyEventHandler((_, args) =>
                    {
                        if (args.Key == VirtualKey.Down)
                        {
                            allDown++;
                            handled = args.Handled;
                            downReceived.Set();
                        }
                    }), true);
                    textBox.AddHandler(UIElement.KeyUpEvent, new KeyEventHandler((_, args) =>
                    {
                        if (args.Key == VirtualKey.Down) upReceived.Set();
                    }), true);
                    TestServices.WindowHelper.WindowContent = panel;
                });
                TestServices.WindowHelper.WaitForIdle();
                FocusHelper.EnsureFocus(textBox, FocusState.Keyboard);
                UIExecutor.Execute(() =>
                {
                    if (testCase.Multiline)
                    {
                        Verify.IsTrue(textBox.Text.Contains("\r"), "Multiline text retains its carriage return");
                    }
                    textBox.Select(testCase.Start, testCase.Length);
                });
                TestServices.WindowHelper.WaitForIdle();

                TestServices.KeyboardHelper.PressKeySequence("$d$_down#$u$_down");
                Verify.IsTrue(downReceived.WaitOne(5000), "Handled-events-too Down was delivered");
                Verify.IsTrue(upReceived.WaitOne(5000), "Down KeyUp was delivered");
                TestServices.WindowHelper.WaitForIdle();
                UIExecutor.Execute(() =>
                {
                    Verify.AreEqual(testCase.ExpectedHandled ? 0 : 1, normalDown);
                    Verify.AreEqual(1, allDown);
                    Verify.AreEqual(testCase.ExpectedHandled, handled);
                    Verify.AreEqual(testCase.ExpectedStart, textBox.SelectionStart);
                    Verify.AreEqual(0, textBox.SelectionLength);
                    Verify.AreEqual(FocusState.Keyboard, textBox.FocusState);
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "Validates that text input is canceled when setting Cancel to true in BeforeTextChanging")]
        public void CanCancelInputtingText()
        {
            const string rootPanelXaml =
                    @"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>
                        <TextBox x:Name='tb'/>
                    </StackPanel>";
            
            StackPanel rootPanel = null;
            TextBox textBox = null;

            UIExecutor.Execute(() =>
            {
                rootPanel = (StackPanel)XamlReader.Load(rootPanelXaml);
                textBox = (TextBox)rootPanel.FindName("tb");

                TestServices.WindowHelper.WindowContent = rootPanel;
            });

            TestServices.WindowHelper.WaitForIdle();
            FocusHelper.EnsureFocus(textBox, FocusState.Keyboard);

            var tbBeforeTextChangingHandler = new Action<object, TextBoxBeforeTextChangingEventArgs>((source, args) =>
            {
                Log.Comment("BeforeTextChanging fired");
                
                // After typing four characters, cancel any subsequent text
                if(args.NewText.Length > 4)
                {
                    args.Cancel = true;
                }
            });

            using (var beforeTextChangingTester = new EventTester<TextBox, TextBoxBeforeTextChangingEventArgs>(textBox, "BeforeTextChanging", tbBeforeTextChangingHandler))
            {
                TestServices.KeyboardHelper.PressKeySequence("tester");
                beforeTextChangingTester.Wait();

                Verify.IsTrue(beforeTextChangingTester.ExecuteCount == 6);
                UIExecutor.Execute(() =>
                {
                    Verify.AreEqual(textBox.Text, "test");
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verify that the new text is what we expect")]
        public void VerifyNewText()
        {
            const string rootPanelXaml =
                    @"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>
                        <TextBox x:Name='tb'/>
                    </StackPanel>";
            
            StackPanel rootPanel = null;
            TextBox textBox = null;

            UIExecutor.Execute(() =>
            {
                rootPanel = (StackPanel)XamlReader.Load(rootPanelXaml);
                textBox = (TextBox)rootPanel.FindName("tb");

                TestServices.WindowHelper.WindowContent = rootPanel;
            });

            TestServices.WindowHelper.WaitForIdle();
            FocusHelper.EnsureFocus(textBox, FocusState.Keyboard);

            var tbBeforeTextChangingHandler = new Action<object, TextBoxBeforeTextChangingEventArgs>((source, args) =>
            {
                Log.Comment("BeforeTextChanging fired");
                Verify.AreEqual(args.NewText, "test");
            });

            using (var beforeTextChangingTester = new EventTester<TextBox, TextBoxBeforeTextChangingEventArgs>(textBox, "BeforeTextChanging", tbBeforeTextChangingHandler))
            {
                UIExecutor.Execute(() =>
                {
                    textBox.Text = "test";
                });

                beforeTextChangingTester.Wait();
                Verify.IsTrue(beforeTextChangingTester.ExecuteCount == 1);
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that BeforeTextChanging, TextChanging, and TextChanged are ordered correctly")]
        public void VerifyTextEventsDoNotFollowBeforeTextChangingCancel()
        {
            const string rootPanelXaml =
                    @"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>
                        <TextBox x:Name='tb'/>
                    </StackPanel>";
            
            StackPanel rootPanel = null;
            TextBox textBox = null;
            string sequence = "";
            const string order = "[BeforeTextChanging][TextChanging][TextChanged][BeforeTextChanging][TextChanging][TextChanged]" +
                                "[BeforeTextChanging][TextChanging][TextChanged][BeforeTextChanging][TextChanging][TextChanged]" +
                                "[BeforeTextChanging][BeforeTextChanging]";

            UIExecutor.Execute(() =>
            {
                rootPanel = (StackPanel)XamlReader.Load(rootPanelXaml);
                textBox = (TextBox)rootPanel.FindName("tb");

                TestServices.WindowHelper.WindowContent = rootPanel;
            });

            TestServices.WindowHelper.WaitForIdle();
            FocusHelper.EnsureFocus(textBox, FocusState.Keyboard);

            var tbBeforeTextChangingHandler = new Action<object, TextBoxBeforeTextChangingEventArgs>((source, args) =>
            {
                Log.Comment("BeforeTextChanging fired");
                sequence = sequence + "[BeforeTextChanging]";
                
                // After typing four characters, cancel any subsequent text
                if(args.NewText.Length > 4)
                {
                    args.Cancel = true;
                }
            });

            var tbTextChangingHandler = new Action<object, TextBoxTextChangingEventArgs>((source, args) =>
            {
                Log.Comment("TextChanging fired");
                sequence = sequence + "[TextChanging]";
            });

            var tbTextChangedHandler = new Action<object, TextChangedEventArgs>((source, args) =>
            {
                Log.Comment("TextChanged fired");
                sequence = sequence + "[TextChanged]";
            });

            using (var textChangingTester = new EventTester<TextBox, TextBoxTextChangingEventArgs>(textBox, "TextChanging", tbTextChangingHandler))
            using (var textChangedTester = new EventTester<TextBox, TextChangedEventArgs>(textBox, "TextChanged", tbTextChangedHandler)) 
            using (var beforeTextChangingTester = new EventTester<TextBox, TextBoxBeforeTextChangingEventArgs>(textBox, "BeforeTextChanging", tbBeforeTextChangingHandler))
            {

                string text = "tester";

                for(int count = 0; count < text.Length; count++)
                {
                    TestServices.KeyboardHelper.PressKeySequence("" + text[count]);
                    beforeTextChangingTester.Wait();

                    if(count < 4 )
                    {
                        textChangingTester.Wait();
                        textChangedTester.Wait();
                    }
                }

                Verify.IsTrue(textChangingTester.ExecuteCount == 4);
                Verify.IsTrue(textChangedTester.ExecuteCount == 4);
                Verify.IsTrue(beforeTextChangingTester.ExecuteCount == 6);
                UIExecutor.Execute(() =>
                {
                    Verify.AreEqual(textBox.Text, "test");
                    Verify.AreEqual(sequence, order);
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "Validates that text inputted programmatically is canceled when setting Cancel to true in BeforeTextChanging")]
        public void CanCancelInputtingTextSetProgrammatically()
        {
            const string rootPanelXaml =
                    @"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>
                        <TextBox x:Name='tb'/>
                    </StackPanel>";
            
            StackPanel rootPanel = null;
            TextBox textBox = null;

            UIExecutor.Execute(() =>
            {
                rootPanel = (StackPanel)XamlReader.Load(rootPanelXaml);
                textBox = (TextBox)rootPanel.FindName("tb");

                TestServices.WindowHelper.WindowContent = rootPanel;
            });

            TestServices.WindowHelper.WaitForIdle();
            FocusHelper.EnsureFocus(textBox, FocusState.Keyboard);

            var tbBeforeTextChangingHandler = new Action<object, TextBoxBeforeTextChangingEventArgs>((source, args) =>
            {
                Log.Comment("BeforeTextChanging fired");
                
                // After typing four characters, cancel any subsequent text
                if(args.NewText.Length > 4)
                {
                    args.Cancel = true;
                }
            });

            using (var beforeTextChangingTester = new EventTester<TextBox, TextBoxBeforeTextChangingEventArgs>(textBox, "BeforeTextChanging", tbBeforeTextChangingHandler))
            {
                UIExecutor.Execute(() =>
                {
                    textBox.Text = "abcd";
                });

                beforeTextChangingTester.Wait();

                UIExecutor.Execute(() =>
                {
                    Verify.AreEqual(textBox.Text, "abcd");
                    textBox.Text = "tester";
                });

                beforeTextChangingTester.Wait();

                Verify.IsTrue(beforeTextChangingTester.ExecuteCount == 2);
                UIExecutor.Execute(() =>
                {
                    Verify.AreEqual(textBox.Text, "abcd");
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "When we cancel, we should verify that the text selection is maintained")]
        public void CancelingMaintainsTextSelection()
        {
            const string rootPanelXaml =
                    @"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>
                        <TextBox x:Name='tb' Text='Hello World'/>
                    </StackPanel>";
            
            StackPanel rootPanel = null;
            TextBox textBox = null;

            UIExecutor.Execute(() =>
            {
                rootPanel = (StackPanel)XamlReader.Load(rootPanelXaml);
                textBox = (TextBox)rootPanel.FindName("tb");

                TestServices.WindowHelper.WindowContent = rootPanel;
            });

            TestServices.WindowHelper.WaitForIdle();
            FocusHelper.EnsureFocus(textBox, FocusState.Keyboard);

            var tbBeforeTextChangingHandler = new Action<object, TextBoxBeforeTextChangingEventArgs>((source, args) =>
            {
                Log.Comment("BeforeTextChanging fired");
                
                args.Cancel = true; 
                Verify.AreEqual(args.NewText, "Heaorld");
            });

            using (var beforeTextChangingTester = new EventTester<TextBox, TextBoxBeforeTextChangingEventArgs>(textBox, "BeforeTextChanging", tbBeforeTextChangingHandler))
            {
                UIExecutor.Execute(() =>
                {
                    textBox.Select(2, 5);
                });

                TestServices.KeyboardHelper.PressKeySequence("a");
                beforeTextChangingTester.Wait();

                UIExecutor.Execute(() =>
                {
                    Verify.AreEqual(textBox.SelectionStart, 2);
                    Verify.AreEqual(textBox.SelectionLength, 5);
                    Verify.AreEqual(textBox.Text, "Hello World");
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "Validates that text inputted through paste is canceled when setting Cancel to true in BeforeTextChanging")]
        public void CanCancelInputtingTextThroughPaste()
        {
            const string rootPanelXaml =
                    @"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>
                        <TextBox x:Name='tb' Text='test'/>
                    </StackPanel>";
            
            StackPanel rootPanel = null;
            TextBox textBox = null;

            UIExecutor.Execute(() =>
            {
                rootPanel = (StackPanel)XamlReader.Load(rootPanelXaml);
                textBox = (TextBox)rootPanel.FindName("tb");

                TestServices.WindowHelper.WindowContent = rootPanel;
            });

            TestServices.WindowHelper.WaitForIdle();
            FocusHelper.EnsureFocus(textBox, FocusState.Keyboard);

            var tbBeforeTextChangingHandler = new Action<object, TextBoxBeforeTextChangingEventArgs>((source, args) =>
            {
                Log.Comment("BeforeTextChanging fired");
                args.Cancel = true;
            });

            using (var textCopied = new EventTester<TextBox, Microsoft.UI.Xaml.Controls.TextControlCopyingToClipboardEventArgs>(textBox, "CopyingToClipboard"))
            {
                Log.Comment("Ctrl+A--->Select All...");
                TestServices.KeyboardHelper.PressKeySequence("$d$_ctrl#$d$_a#$u$_a#$u$_ctrl");
                TestServices.WindowHelper.WaitForIdle();
                Log.Comment("Ctrl+C--->Copy...");
                TestServices.KeyboardHelper.Copy();
                textCopied.Wait();
            }

            using (var beforeTextChangingTester = new EventTester<TextBox, TextBoxBeforeTextChangingEventArgs>(textBox, "BeforeTextChanging", tbBeforeTextChangingHandler))
            using (var textPasted = new EventTester<TextBox, TextControlPasteEventArgs>(textBox, "Paste"))
            {
                Log.Comment("Ctrl+A--->Select All...");
                TestServices.KeyboardHelper.PressKeySequence("$d$_ctrl#$d$_a#$u$_a#$u$_ctrl");
                TestServices.WindowHelper.WaitForIdle();
                Log.Comment("Ctrl+V--->Paste...");
                TestServices.KeyboardHelper.Paste();
                beforeTextChangingTester.Wait();
                textPasted.Wait();

                UIExecutor.Execute(() =>
                {
                    Verify.AreEqual(textBox.Text, "test");
                });
            }
        }
        
        [TestMethod]
        [TestProperty("Description", "When we cancel incoming text, we need to make sure that the undo stack is cleared")]
        public void VerifyUndoStackClearedAfterCancel()
        {
            const string rootPanelXaml =
                    @"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>
                        <TextBox x:Name='tb'/>
                    </StackPanel>";
            
            StackPanel rootPanel = null;
            TextBox textBox = null;

            UIExecutor.Execute(() =>
            {
                rootPanel = (StackPanel)XamlReader.Load(rootPanelXaml);
                textBox = (TextBox)rootPanel.FindName("tb");

                TestServices.WindowHelper.WindowContent = rootPanel;
            });

            TestServices.WindowHelper.WaitForIdle();
            FocusHelper.EnsureFocus(textBox, FocusState.Keyboard);

            var tbBeforeTextChangingHandler = new Action<object, TextBoxBeforeTextChangingEventArgs>((source, args) =>
            {
                Log.Comment("BeforeTextChanging fired");
                
                // After typing four characters, cancel any subsequent text
                if(args.NewText.Length > 4)
                {
                    args.Cancel = true;
                }
            });

            using (var beforeTextChangingTester = new EventTester<TextBox, TextBoxBeforeTextChangingEventArgs>(textBox, "BeforeTextChanging", tbBeforeTextChangingHandler))
            {
                TestServices.KeyboardHelper.PressKeySequence("tester");
                beforeTextChangingTester.Wait();

                Verify.IsTrue(beforeTextChangingTester.ExecuteCount == 6);
                UIExecutor.Execute(() =>
                {
                    Verify.AreEqual(textBox.Text, "test");
                });

                //Undo
                TestServices.KeyboardHelper.PressKeySequence("$d$_ctrlscan#$d$_u#$u$_u#$u$_ctrlscan");
                UIExecutor.Execute(() =>
                {
                    Verify.AreEqual(textBox.Text, "test");
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "WHen we cancel, no bindings should be updated")]
        public void CancelingShouldAlsoCancelBindingChange()
        {
            const string rootPanelXaml =
                    @"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>
                        <TextBox x:Name='tbSource' FontSize='20' Width='200' Text='test' />
                        <TextBox x:Name='tb' FontSize='20' Width='200' Text='{Binding Text, ElementName = tbSource}'/>
                    </StackPanel>";
            
            StackPanel rootPanel = null;
            TextBox textBox = null;
            TextBox sourceTextBox = null;

            UIExecutor.Execute(() =>
            {
                rootPanel = (StackPanel)XamlReader.Load(rootPanelXaml);
                textBox = (TextBox)rootPanel.FindName("tb");
                sourceTextBox = (TextBox)rootPanel.FindName("tbSource");

                TestServices.WindowHelper.WindowContent = rootPanel;
            });

            TestServices.WindowHelper.WaitForIdle();
            FocusHelper.EnsureFocus(sourceTextBox, FocusState.Keyboard);

            var tbBeforeTextChangingHandler = new Action<object, TextBoxBeforeTextChangingEventArgs>((source, args) =>
            {
                Log.Comment("BeforeTextChanging fired");
                args.Cancel = true;
            });

            using (var beforeTextChangingTester = new EventTester<TextBox, TextBoxBeforeTextChangingEventArgs>(sourceTextBox, "BeforeTextChanging", tbBeforeTextChangingHandler))
            {
                UIExecutor.Execute(() =>
                {
                    sourceTextBox.Text = "XYZ";
                });

                beforeTextChangingTester.Wait();

               UIExecutor.Execute(() =>
                {
                    Verify.AreEqual(sourceTextBox.Text, "test");
                    Verify.AreEqual(textBox.Text, "test");
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "Validates textbox control BeforeTextChanging event re-entrancy call does not crash")]
        [TestProperty("Hosting:Mode", "WPF")]
        public void TextBoxBeforeTextChangingReentrancyCheck()
        {
            const string rootPanelXaml =
                    @"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>
                        <TextBlock x:Name='textBlock' FontSize='20' Width='200' Text='TextBlock' />
                        <TextBox x:Name='tb' FontSize='20' Width='200' Text='{Binding Text, ElementName = textBlock}'/>
                    </StackPanel>";
            
            StackPanel rootPanel = null;
            TextBox textBox = null;
            TextBlock textBlock = null;

            UIExecutor.Execute(() =>
            {
                rootPanel = (StackPanel)XamlReader.Load(rootPanelXaml);
                textBox = (TextBox)rootPanel.FindName("tb");
                textBlock = (TextBlock)rootPanel.FindName("textBlock");

                TestServices.WindowHelper.WindowContent = rootPanel;
            });

            TestServices.WindowHelper.WaitForIdle();
            FocusHelper.EnsureFocus(textBox, FocusState.Keyboard);

            using (var beforeTextChangingTester = new EventTester<TextBox, TextBoxBeforeTextChangingEventArgs>(textBox, "BeforeTextChanging"))
            {
                UIExecutor.Execute(() =>
                {
                    textBlock.Text = "XYZ";
                });

                beforeTextChangingTester.Wait();
            }
        }

        [TestMethod]
        [TestProperty("TestPass:ExcludeOn", "WindowsCore")]
        public void VerifyVisiblePlaceholderIsInControlAccessibilityView()
        {
            const string rootPanelXaml =
                    @"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>
                        <Button x:Name='button' Content='Button' />
                        <TextBox x:Name='textBox' PlaceholderText='Placeholder' />
                    </StackPanel>";

            StackPanel rootPanel = null;
            Button button = null;
            TextBox textBox = null;

            UIExecutor.Execute(() =>
            {
                rootPanel = (StackPanel)XamlReader.Load(rootPanelXaml);
                button = (Button)rootPanel.FindName("button");
                textBox = (TextBox)rootPanel.FindName("textBox");
                TestServices.WindowHelper.WindowContent = rootPanel;
            });

            TestServices.WindowHelper.WaitForIdle();
            FocusHelper.EnsureFocus(button, FocusState.Keyboard);
            TestServices.WindowHelper.WaitForIdle();

            UIExecutor.Execute(() =>
            {
                var placeholder = (TextBlock)VisualTreeUtils.FindNameInSubtree(textBox, "PlaceholderTextContentPresenter");

                Verify.AreEqual(Visibility.Visible, placeholder.Visibility);
                Verify.AreEqual(
                    Microsoft.UI.Xaml.Automation.Peers.AccessibilityView.Control,
                    Microsoft.UI.Xaml.Automation.AutomationProperties.GetAccessibilityView(placeholder));
            });
        }

        [TestMethod]
        [TestProperty("TestPass:ExcludeOn", "WindowsCore")]
        public void VerifyTextBoxPlaceholderForeground()
        {
            const string rootPanelXaml =
                    @"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>
                        <Button x:Name='button' Content='Button' />
                        <TextBox x:Name='tb' FontSize='20' Width='200' PlaceholderText='Hello World' PlaceholderForeground='Yellow'/>
                    </StackPanel>";
            
            StackPanel rootPanel = null;
            TextBox textBox = null;
            Button button = null;
            TextBlock placeholdertb = null;

            UIExecutor.Execute(() =>
            {
                rootPanel = (StackPanel)XamlReader.Load(rootPanelXaml);
                textBox = (TextBox)rootPanel.FindName("tb");
                button = (Button)rootPanel.FindName("button");
                TestServices.WindowHelper.WindowContent = rootPanel;
            });
            
            Log.Comment("Test case: Unfocused");
            TestServices.WindowHelper.WaitForIdle();
            FocusHelper.EnsureFocus(button, FocusState.Keyboard);
            TestServices.WindowHelper.WaitForIdle();

            UIExecutor.Execute(() =>
            {
                placeholdertb = (TextBlock)VisualTreeUtils.FindNameInSubtree(textBox, "PlaceholderTextContentPresenter");
                
                var solidColorBrush = placeholdertb.Foreground as XamlMedia.SolidColorBrush;
                Verify.IsNotNull(solidColorBrush);
                Verify.AreEqual(Colors.Yellow, solidColorBrush.Color, "Verify Foreground");
            });
            
            Log.Comment("Test case: Focused");
            FocusHelper.EnsureFocus(textBox, FocusState.Keyboard);
            TestServices.WindowHelper.WaitForIdle();

            UIExecutor.Execute(() =>
            {
                var solidColorBrush = placeholdertb.Foreground as XamlMedia.SolidColorBrush;
                Verify.IsNotNull(solidColorBrush);
                Verify.AreEqual(Colors.Yellow, solidColorBrush.Color, "Verify Foreground");
            });

            Log.Comment("Test case: FocusedAfterSetting");
            UIExecutor.Execute(() =>
            {
                textBox.PlaceholderForeground = new Microsoft.UI.Xaml.Media.SolidColorBrush(Colors.Red);
            });
            TestServices.WindowHelper.WaitForIdle();

            UIExecutor.Execute(() =>
            {
                var solidColorBrush = placeholdertb.Foreground as XamlMedia.SolidColorBrush;
                Verify.IsNotNull(solidColorBrush);
                Verify.AreEqual(Colors.Red, solidColorBrush.Color, "Verify Foreground");
            });

            Log.Comment("Test case: Unfocused2");
            FocusHelper.EnsureFocus(button, FocusState.Keyboard);
            TestServices.WindowHelper.WaitForIdle();

            UIExecutor.Execute(() =>
            {
                var solidColorBrush = placeholdertb.Foreground as XamlMedia.SolidColorBrush;
                Verify.IsNotNull(solidColorBrush);
                Verify.AreEqual(Colors.Red, solidColorBrush.Color, "Verify Foreground");
            });

            Log.Comment("Test case: Disabled");
            FocusHelper.EnsureFocus(textBox, FocusState.Keyboard);

            UIExecutor.Execute(() =>
            {
                textBox.IsEnabled = false;
            });
            TestServices.WindowHelper.WaitForIdle();

            UIExecutor.Execute(() =>
            {
                var solidColorBrush = placeholdertb.Foreground as XamlMedia.SolidColorBrush;
                Verify.IsNotNull(solidColorBrush);
                Verify.AreEqual(Colors.Red, solidColorBrush.Color, "Verify Foreground");
            });

            Log.Comment("Test case: DisabledAfterSetting");
            UIExecutor.Execute(() =>
            {
                textBox.PlaceholderForeground = new Microsoft.UI.Xaml.Media.SolidColorBrush(Colors.Blue);
            });
            TestServices.WindowHelper.WaitForIdle();

            UIExecutor.Execute(() =>
            {
                var solidColorBrush = placeholdertb.Foreground as XamlMedia.SolidColorBrush;
                Verify.IsNotNull(solidColorBrush);
                Verify.AreEqual(Colors.Blue, solidColorBrush.Color, "Verify Foreground");
            });
        }

        [TestMethod]
        [TestProperty("TestPass:ExcludeOn", "WindowsCore")]
        public void VerifyTextBoxPlaceholderForegroundPersistBetweenThemeChanges()
        {
            const string rootPanelXaml =
                    @"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>
                        <Button x:Name='button' Content='Button' />
                        <TextBox x:Name='tb' FontSize='20' Width='200' PlaceholderText='Hello World' PlaceholderForeground='Yellow'/>
                    </StackPanel>";

            StackPanel rootPanel = null;
            TextBox textBox = null;
            Button button = null;
            TextBlock placeholdertb = null;

            UIExecutor.Execute(() =>
            {
                rootPanel = (StackPanel)XamlReader.Load(rootPanelXaml);
                textBox = (TextBox)rootPanel.FindName("tb");
                button = (Button)rootPanel.FindName("button");

                rootPanel.RequestedTheme = Microsoft.UI.Xaml.ElementTheme.Dark;

                TestServices.WindowHelper.WindowContent = rootPanel;
            });

            TestServices.WindowHelper.WaitForIdle();

            FocusHelper.EnsureFocus(button, FocusState.Keyboard);
            TestServices.WindowHelper.WaitForIdle();

            UIExecutor.Execute(() =>
            {
                placeholdertb = (TextBlock)VisualTreeUtils.FindNameInSubtree(textBox, "PlaceholderTextContentPresenter");
                
                var solidColorBrush = placeholdertb.Foreground as XamlMedia.SolidColorBrush;
                Verify.IsNotNull(solidColorBrush);
                Verify.AreEqual(Colors.Yellow, solidColorBrush.Color, "Verify Foreground (Dark theme)");
            });

            // Test Light theme:
            UIExecutor.Execute(() =>
            {
                rootPanel.RequestedTheme = Microsoft.UI.Xaml.ElementTheme.Light;
            });
            TestServices.WindowHelper.WaitForIdle();

            UIExecutor.Execute(() =>
            {
                var solidColorBrush = placeholdertb.Foreground as XamlMedia.SolidColorBrush;
                Verify.IsNotNull(solidColorBrush);
                Verify.AreEqual(Colors.Yellow, solidColorBrush.Color, "Verify Foreground (Lught theme)");
            });
        }

        [TestMethod]
        [TestProperty("IsolationLevel", "Method")]
        [TestProperty("TestPass:ExcludeOn", "WindowsCore")]
        [TestProperty("Hosting:Mode", "WPF")]
        public void VerifyTextBoxPlaceholderForegroundHC()
        {
            const string rootPanelXaml =
                    @"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>
                        <Button x:Name='button' Content='Button' />
                        <TextBox x:Name='tb' FontSize='20' Width='200' PlaceholderText='Hello World' PlaceholderForeground='Yellow'/>
                    </StackPanel>";
            
            StackPanel rootPanel = null;
            TextBox textBox = null;
            Button button = null;
            TextBlock placeholdertb = null;

            UIExecutor.Execute(() =>
            {
                rootPanel = (StackPanel)XamlReader.Load(rootPanelXaml);
                textBox = (TextBox)rootPanel.FindName("tb");
                button = (Button)rootPanel.FindName("button");
                TestServices.ThemingHelper.HighContrastTheme = HighContrastTheme.Test;
                TestServices.WindowHelper.WindowContent = rootPanel;
            });

            TestServices.WindowHelper.WaitForIdle();
            FocusHelper.EnsureFocus(button, FocusState.Keyboard);

            Log.Comment("Unfocused");
            TestServices.WindowHelper.WaitForIdle();
            UIExecutor.Execute(() =>
            {
                placeholdertb = (TextBlock)VisualTreeUtils.FindNameInSubtree(textBox, "PlaceholderTextContentPresenter");
                
                var solidColorBrush = placeholdertb.Foreground as XamlMedia.SolidColorBrush;
                Verify.IsNotNull(solidColorBrush);
                Verify.AreEqual(Colors.Yellow, solidColorBrush.Color, "Verify Foreground");
            });

            FocusHelper.EnsureFocus(textBox, FocusState.Keyboard);
            Log.Comment("Focused");

            TestServices.WindowHelper.WaitForIdle();
            UIExecutor.Execute(() =>
            {
                var solidColorBrush = placeholdertb.Foreground as XamlMedia.SolidColorBrush;
                Verify.IsNotNull(solidColorBrush);
                Verify.AreEqual(Colors.Yellow, solidColorBrush.Color, "Verify Foreground");
            });

            UIExecutor.Execute(() =>
            {
                textBox.PlaceholderForeground = new Microsoft.UI.Xaml.Media.SolidColorBrush(Colors.Red);
            });

            Log.Comment("FocusedAfterSetting");
            TestServices.WindowHelper.WaitForIdle();
            UIExecutor.Execute(() =>
            {
                var solidColorBrush = placeholdertb.Foreground as XamlMedia.SolidColorBrush;
                Verify.IsNotNull(solidColorBrush);
                Verify.AreEqual(Colors.Red, solidColorBrush.Color, "Verify Foreground");
            });


            FocusHelper.EnsureFocus(button, FocusState.Keyboard);
            Log.Comment("Unfocused_2");

            TestServices.WindowHelper.WaitForIdle();
            UIExecutor.Execute(() =>
            {
                var solidColorBrush = placeholdertb.Foreground as XamlMedia.SolidColorBrush;
                Verify.IsNotNull(solidColorBrush);
                Verify.AreEqual(Colors.Red, solidColorBrush.Color, "Verify Foreground");
            });

            FocusHelper.EnsureFocus(textBox, FocusState.Keyboard);

            UIExecutor.Execute(() =>
            {
                textBox.IsEnabled = false;
            });

            Log.Comment("Disabled");
            TestServices.WindowHelper.WaitForIdle();
            UIExecutor.Execute(() =>
            {
                var solidColorBrush = placeholdertb.Foreground as XamlMedia.SolidColorBrush;
                Verify.IsNotNull(solidColorBrush);
                Verify.AreEqual(Colors.Red, solidColorBrush.Color, "Verify Foreground");
            });

            UIExecutor.Execute(() =>
            {
                textBox.PlaceholderForeground = new Microsoft.UI.Xaml.Media.SolidColorBrush(Colors.Blue);
            });

            Log.Comment("DisabledAfterSetting");
            TestServices.WindowHelper.WaitForIdle();
            UIExecutor.Execute(() =>
            {
                var solidColorBrush = placeholdertb.Foreground as XamlMedia.SolidColorBrush;
                Verify.IsNotNull(solidColorBrush);
                Verify.AreEqual(Colors.Blue, solidColorBrush.Color, "Verify Foreground");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Validates that text alignment can be set on placeholder text.")]
        [TestProperty("TestPass:ExcludeOn", "WindowsCore")]
        [TestProperty("Hosting:Mode", "WPF")]
        public void VerifyPlaceholderTextAlignment()
        {
            const string rootPanelXaml =
                    @"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>
                        <Button x:Name='btn'> Button </Button>
                        <TextBox x:Name='tb' PlaceholderText='PlaceHolder' TextAlignment='Right'/>
                    </StackPanel>";

            StackPanel rootPanel = null;
            Button btn = null;
            TextBox tb = null;

            UIExecutor.Execute(() =>
            {
                rootPanel = (StackPanel)XamlReader.Load(rootPanelXaml);
                btn = (Button)rootPanel.FindName("btn");
                tb = (TextBox)rootPanel.FindName("tb");
                TestServices.WindowHelper.WindowContent = rootPanel;
            });

            TestServices.WindowHelper.WaitForIdle();
            FocusHelper.EnsureFocus(btn, FocusState.Pointer);
            TestServices.WindowHelper.WaitForIdle();

            UIExecutor.Execute(() =>
            {
                var placeholdertb = (TextBlock)VisualTreeUtils.FindNameInSubtree(tb, "PlaceholderTextContentPresenter");
                Verify.AreEqual(TextAlignment.Right, placeholdertb.TextAlignment, "Verify TextAlignment");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Validates that placeholder text does not overlap with textbox text.")]
        [TestProperty("TestPass:ExcludeOn", "WindowsCore")]
        public void VerifyPlaceholderTextDoesNotShowWhenTextIsNotEmpty()
        {
            const string rootPanelXaml =
                    @"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>
                        <Button x:Name='btn'> Button </Button>
                        <TextBox x:Name='tb' Text='Lorem Ipsum'/>
                    </StackPanel>";

            StackPanel rootPanel = null;
            Button btn = null;
            TextBox txb = null;
            TextBlock placeholdertb = null;

            UIExecutor.Execute(() =>
            {
                rootPanel = (StackPanel)XamlReader.Load(rootPanelXaml);
                btn = (Button)rootPanel.FindName("btn");
                txb = (TextBox)rootPanel.FindName("tb");
                TestServices.WindowHelper.WindowContent = rootPanel;
            });

            TestServices.WindowHelper.WaitForIdle();
            FocusHelper.EnsureFocus(btn, FocusState.Pointer);
            TestServices.WindowHelper.WaitForIdle();

            UIExecutor.Execute(() =>
            {
                placeholdertb = (TextBlock)VisualTreeUtils.FindNameInSubtree(txb, "PlaceholderTextContentPresenter");
                
                Verify.AreEqual(Visibility.Collapsed, placeholdertb.Visibility, "Verify Visibility");
            });
            TestServices.WindowHelper.WaitForIdle();
            
            Log.Comment("Set PlaceholderText");
            UIExecutor.Execute(() =>
            {
                txb.PlaceholderText = "PLACEHOLDER";
            });
            TestServices.WindowHelper.WaitForIdle();

            UIExecutor.Execute(() =>
            {
                Verify.AreEqual(Visibility.Collapsed, placeholdertb.Visibility, "Verify Visibility");
            });

            Log.Comment("Set TextBox.Text");
            UIExecutor.Execute(() =>
            {
                txb.Text = "";
            });
            TestServices.WindowHelper.WaitForIdle();
            
            UIExecutor.Execute(() =>
            {
                Verify.AreEqual(Visibility.Visible, placeholdertb.Visibility, "Verify Visibility");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verify Hold on grippers invokes Context Menu.")]
        [TestProperty("TestPass:ExcludeOn", "WindowsCore")]
        [TestProperty("Hosting:Mode", "WPF")]
        [TestProperty("Ignore", "True")] // WinUI 3: TextBoxTests.VerifyGripperHoldBringsUpContextMenu is unreliable
        public void VerifyGripperHoldBringsUpContextMenu()
        {
            const string rootPanelXaml =
                    @"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>
                        <Button x:Name='btn'> Button </Button>
                        <TextBox x:Name='tb' Text='LoremIpsumdfgdgdsfkghsfgkjdsghjkdshgksdjghsdkjghdskfghdksjghdskghdsdkfgjhdslkgjhdklfghlfdkj'/>
                    </StackPanel>";

            StackPanel rootPanel = null;
            Button btn = null;
            TextBox txb = null;
            FrameworkElement rectToTap = null;

            UIExecutor.Execute(() =>
            {
                rootPanel = (StackPanel)XamlReader.Load(rootPanelXaml);
                btn = (Button)rootPanel.FindName("btn");
                txb = (TextBox)rootPanel.FindName("tb");
                TestServices.WindowHelper.WindowContent = rootPanel;
            });

            TestServices.WindowHelper.WaitForIdle();
            FocusHelper.EnsureFocus(txb, FocusState.Pointer);

            using (var selectionChanged = new EventTester<TextBox, RoutedEventArgs>(txb, "SelectionChanged"))
            {
                TestServices.InputHelper.DoubleTap(txb);
                selectionChanged.Wait();
            }

            TestServices.WindowHelper.WaitForIdle();
            UIExecutor.Execute(() =>
            {
                var popups = XamlMedia.VisualTreeHelper.GetOpenPopupsForXamlRoot(btn.XamlRoot);
                foreach (var p in popups)
                {
                    FrameworkElement gripper = p.Child as FrameworkElement;
                    rectToTap = VisualTreeUtils.FindElementOfTypeInSubtree<Microsoft.UI.Xaml.Shapes.Rectangle>(gripper);

                    // If we find a popup with a rectantgle in it, we assume it is the gripper, and tap on the rectangle.
                    if (rectToTap != null) { break; }
                }
            });
            TestServices.WindowHelper.WaitForIdle();

            using (var contextMenuOpening = new EventTester<TextBox, ContextMenuEventArgs>(txb, "ContextMenuOpening"))
            {
                Verify.IsNotNull(rectToTap);
                TestServices.InputHelper.Hold(rectToTap);
                contextMenuOpening.Wait(TimeSpan.FromSeconds(2));
            }
            TestServices.WindowHelper.WaitForIdle();
            using (TestServices.KeyboardHelper.CreateKeyboardWaitKindGuard(KeyboardWaitKind.None))
            {
                TestServices.KeyboardHelper.Escape();
                TestServices.WindowHelper.WaitForIdle();
            }

        }
    }
}
