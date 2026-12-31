// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.Diagnostics;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Private.Controls;
using Common;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace MUXControlsTestApp.Utilities
{
    // Utility class used to turn on private logging and automatically turn it off when the instance gets disposed.
    //
    // The controls raise LoggingMessage synchronously on the UI thread, thousands of times per layout pass, and a single
    // Log.Comment call can block for several seconds when the test machine is slow to write its log. Writing from the event
    // handler therefore stalls the UI thread that the test is waiting on. So the messages are only queued there, with the
    // time they were raised, and Dispose writes them to the log after the logging is turned off. Only the latest ones are
    // kept: they show what led up to a timeout, and some tests raise tens of thousands of messages.
    public class PrivateLoggingHelper : IDisposable
    {
        private const int MaxMessages = 2000;

        private readonly ConcurrentQueue<string> _messages = new ConcurrentQueue<string>();
        private readonly Stopwatch _stopwatch = Stopwatch.StartNew();
        private int _droppedMessages = 0;

        public PrivateLoggingHelper() : this(null)
        {
        }

        public PrivateLoggingHelper(string type) : this(type, isLoggingInfoLevel: true, isLoggingVerboseLevel: true)
        {
        }

        public PrivateLoggingHelper(string type, bool isLoggingInfoLevel, bool isLoggingVerboseLevel)
        {
            Types = new List<string>(1);
            Types.Add(type);
            Initialize(isLoggingInfoLevel, isLoggingVerboseLevel);
        }

        public PrivateLoggingHelper(string type1, string type2) : this(type1, type2, isLoggingInfoLevel: true, isLoggingVerboseLevel: true)
        {
        }

        public PrivateLoggingHelper(string type1, string type2, bool isLoggingInfoLevel, bool isLoggingVerboseLevel)
        {
            Types = new List<string>(2);
            Types.Add(type1);
            Types.Add(type2);
            Initialize(isLoggingInfoLevel, isLoggingVerboseLevel);
        }

        public PrivateLoggingHelper(List<string> types, bool isLoggingInfoLevel, bool isLoggingVerboseLevel)
        {
            Types = types;
            Initialize(isLoggingInfoLevel, isLoggingVerboseLevel);
        }

        public List<string> Types
        {
            get;
            set;
        }

        public void Dispose()
        {
            RunOnUIThread.Execute(() =>
            {
                string typeNames = Types.Count == 1 ? "type" : "types";

                foreach (string type in Types)
                {
                    typeNames += " " + type;
                }

                Log.Comment("PrivateLoggingHelper disposal: Turning off private logging for {0}.", typeNames);
                foreach (string type in Types)
                {
                    MUXControlsTestHooks.SetOutputDebugStringLevelForType(type, isLoggingInfoLevel: false, isLoggingVerboseLevel: false);
                    MUXControlsTestHooks.SetLoggingLevelForType(type, isLoggingInfoLevel: false, isLoggingVerboseLevel: false);
                }
                MUXControlsTestHooks.LoggingMessage -= MUXControlsTestHooks_LoggingMessage;
            });

            Log.Comment("Private log messages, with the time since the logging was turned on ({0} earlier ones were dropped):", _droppedMessages);
            while (_messages.TryDequeue(out string message))
            {
                Log.Comment(message);
            }
        }

        private void Initialize(bool isLoggingInfoLevel, bool isLoggingVerboseLevel)
        {
            Debug.Assert(isLoggingInfoLevel || isLoggingVerboseLevel);

            RunOnUIThread.Execute(() =>
            {
                string typeNames = Types.Count == 1 ? "type " : "types ";

                foreach (string type in Types)
                {
                    typeNames += type + ", ";
                }

                Log.Comment("PrivateLoggingHelper creation: Turning on private logging for {0} isLoggingInfoLevel={1}, isLoggingVerboseLevel={2}.",
                    typeNames, isLoggingInfoLevel, isLoggingVerboseLevel);

                foreach (string type in Types)
                {
                    MUXControlsTestHooks.SetOutputDebugStringLevelForType(type, isLoggingInfoLevel, isLoggingVerboseLevel);
                    MUXControlsTestHooks.SetLoggingLevelForType(type, isLoggingInfoLevel, isLoggingVerboseLevel);
                }

                MUXControlsTestHooks.LoggingMessage += MUXControlsTestHooks_LoggingMessage;
            });
        }

        private void MUXControlsTestHooks_LoggingMessage(object sender, MUXControlsTestHooksLoggingMessageEventArgs args)
        {
            string msg = args.Message.Substring(0, args.Message.Length - 1);
            string senderName = string.Empty;

            try
            {
                FrameworkElement fe = sender as FrameworkElement;

                if (fe != null)
                {
                    senderName = "s:" + fe.Name + ", ";
                }
            }
            catch
            {
            }

            string level = args.IsVerboseLevel ? "Verbose: " : "Info:    ";
            _messages.Enqueue("  " + _stopwatch.ElapsedMilliseconds + "ms " + level + senderName + "m:" + msg);

            if (_messages.Count > MaxMessages && _messages.TryDequeue(out _))
            {
                _droppedMessages++;
            }
        }
    }
}
