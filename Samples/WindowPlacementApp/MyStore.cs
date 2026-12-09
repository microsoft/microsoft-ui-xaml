// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.
using System;
using Microsoft.UI.Windowing;
using Windows.Graphics;
using Windows.Storage;

namespace WindowPlacementApp
{
    // The app's own placement storage for spec example 5 (Setup AppStorage). It stores every field
    // of AppWindowPlacementDetails, separate from WinUI's private record.
    public static class MyStore
    {
        private const string Container = "WindowPlacementApp.MyStore";

        public static void Save(string id, AppWindowPlacementDetails details)
        {
            var value = new ApplicationDataCompositeValue
            {
                ["Dpi"] = details.Dpi,
                ["State"] = (int)details.State,
                ["PresenterKind"] = (int)details.PresenterKind,
                ["DeviceName"] = details.DeviceName ?? "",
                ["VirtualDesktopId"] = details.VirtualDesktopId ?? Guid.Empty,
            };
            PutRect(value, "Normal", details.NormalRect);
            PutRect(value, "Work", details.WorkArea);
            PutRect(value, "Arrange", details.SnappedRect);
            ApplicationData.Current.LocalSettings.CreateContainer(Container, ApplicationDataCreateDisposition.Always).Values[id] = value;
        }

        public static AppWindowPlacementDetails Load(string id)
        {
            if (!ApplicationData.Current.LocalSettings.Containers.TryGetValue(Container, out ApplicationDataContainer container) ||
                !container.Values.TryGetValue(id, out object stored) ||
                stored is not ApplicationDataCompositeValue value)
            {
                return null;
            }
            AppWindowPlacementState state;
            AppWindowPresenterKind presenter;
            if (value.ContainsKey("State"))
            {
                state = (AppWindowPlacementState)(int)value["State"];
                presenter = (AppWindowPresenterKind)(int)value["PresenterKind"];
            }
            else
            {
                // Read records from the earlier flags-based prototype.
                int show = (int)value["ShowCmd"];
                long flags = (long)value["Flags"];
                bool minimized = show is 2 or 6 or 7 or 11;
                state = minimized
                    ? ((flags & 2) != 0 ? AppWindowPlacementState.MinimizedFromMaximized :
                        (flags & 8) != 0 ? AppWindowPlacementState.MinimizedFromSnapped : AppWindowPlacementState.Minimized)
                    : show == 3 ? AppWindowPlacementState.Maximized :
                        (flags & 16) != 0 ? AppWindowPlacementState.Snapped : AppWindowPlacementState.Normal;
                presenter = (flags & 64) != 0 ? AppWindowPresenterKind.FullScreen : AppWindowPresenterKind.Overlapped;
            }
            RectInt32 normalRect = GetRect(value, "Normal");
            var details = new AppWindowPlacementDetails();
            details.NormalRect = normalRect;
            details.WorkArea = GetRect(value, "Work");
            details.Dpi = (int)value["Dpi"];
            details.State = state;
            details.PresenterKind = presenter;
            details.SnappedRect = GetRect(value, "Arrange");
            details.DeviceName = (string)value["DeviceName"];
            details.VirtualDesktopId = value.TryGetValue("VirtualDesktopId", out object desktopId)
                ? (Guid)desktopId : null;
            return details;
        }

        private static void PutRect(ApplicationDataCompositeValue value, string name, RectInt32 r)
        {
            value[name + "X"] = r.X;
            value[name + "Y"] = r.Y;
            value[name + "W"] = r.Width;
            value[name + "H"] = r.Height;
        }

        private static RectInt32 GetRect(ApplicationDataCompositeValue value, string name) =>
            new RectInt32((int)value[name + "X"], (int)value[name + "Y"], (int)value[name + "W"], (int)value[name + "H"]);
    }
}
