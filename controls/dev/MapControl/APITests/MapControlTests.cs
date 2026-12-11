// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using Common;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using Microsoft.UI.Xaml.Controls;
using MUXControlsTestApp.Utilities;
using Windows.Devices.Geolocation;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{

    [TestClass]
    public class MapControlTests : ApiTestBase
    {
        // Scenario: on a MapControl that is not in the tree (no web view yet), add a MapElementsLayer and then insert two
        //           MapIcons into the layer, replace the first one, remove the second one, clear the layer and add an icon
        //           again, letting the UI thread go idle after each edit.
        // Expected: every edit succeeds and the layer's MapElements hold exactly the expected icons (same objects), in
        //           order, with their locations; the map keeps the layer.
        // A failure means: editing a layer's MapElements before the map loads fails or leaves the wrong icons; an
        //           out-of-range access in the layer's element-id bookkeeping (a fire_and_forget handler) surfaces as a
        //           crash of the test.
        [TestMethod]
        [TestProperty("Description", "Verifies inserting, replacing, removing and clearing MapIcons of a MapElementsLayer whose MapControl has not loaded its web view.")]
        public void MapControlLayerElementEditsBeforeTheMapLoads()
        {
            MapControl map = null;
            MapElementsLayer layer = null;
            MapIcon first = null;
            MapIcon second = null;
            MapIcon replacement = null;

            RunOnUIThreadGuarded(() =>
            {
                map = new MapControl();
                layer = new MapElementsLayer();
                map.Layers.Add(layer);
                first = Icon(47.5, -122.25);
                second = Icon(-33.75, 151.5);
                replacement = Icon(51.5, -0.125);

                layer.MapElements.Add(first);
                layer.MapElements.Add(second);
            });
            IdleSynchronizer.Wait();

            RunOnUIThreadGuarded(() =>
            {
                VerifyElements(layer, "after inserting two icons", first, second);
                layer.MapElements[0] = replacement;
            });
            IdleSynchronizer.Wait();

            RunOnUIThreadGuarded(() =>
            {
                VerifyElements(layer, "after replacing the first icon", replacement, second);
                layer.MapElements.RemoveAt(1);
            });
            IdleSynchronizer.Wait();

            RunOnUIThreadGuarded(() =>
            {
                VerifyElements(layer, "after removing the second icon", replacement);
                layer.MapElements.Clear();
            });
            IdleSynchronizer.Wait();

            RunOnUIThreadGuarded(() =>
            {
                VerifyElements(layer, "after clearing the layer");
                layer.MapElements.Add(second);
            });
            IdleSynchronizer.Wait();

            RunOnUIThreadGuarded(() =>
            {
                VerifyElements(layer, "after adding an icon to the cleared layer", second);
                Verify.AreEqual(1, map.Layers.Count, "The map still has one layer");
                Verify.IsTrue(IsSameObject(layer, map.Layers[0]), "The map still has the edited layer");
            });
        }

        private static MapIcon Icon(double latitude, double longitude)
        {
            return new MapIcon() { Location = new Geopoint(new BasicGeoposition() { Latitude = latitude, Longitude = longitude }) };
        }

        private static void VerifyElements(MapElementsLayer layer, string context, params MapIcon[] expected)
        {
            IList<MapElement> elements = layer.MapElements;
            Verify.AreEqual(expected.Length, elements.Count, "MapElements count " + context);
            for (int i = 0; i < expected.Length && i < elements.Count; i++)
            {
                Verify.IsTrue(IsSameObject(expected[i], elements[i]), "MapElements[" + i + "] is the expected icon " + context);
                var icon = elements[i] as MapIcon;
                Verify.IsNotNull(icon, "MapElements[" + i + "] is a MapIcon " + context);
                BasicGeoposition position = icon.Location.Position;
                BasicGeoposition expectedPosition = expected[i].Location.Position;
                Verify.AreEqual(expectedPosition.Latitude, position.Latitude, "Latitude of MapElements[" + i + "] " + context);
                Verify.AreEqual(expectedPosition.Longitude, position.Longitude, "Longitude of MapElements[" + i + "] " + context);
            }
        }

        // The projection can return a new wrapper for an object read back from a collection, so compare the COM identity
        // (IUnknown) of the underlying objects instead of the wrappers.
        private static bool IsSameObject(object expected, object actual)
        {
            if (expected == null || actual == null)
            {
                return expected == null && actual == null;
            }
            IntPtr expectedUnknown = IntPtr.Zero;
            IntPtr actualUnknown = IntPtr.Zero;
            try
            {
                expectedUnknown = IdentityUnknown(expected);
                actualUnknown = IdentityUnknown(actual);
                return expectedUnknown == actualUnknown;
            }
            finally
            {
                if (expectedUnknown != IntPtr.Zero) { Marshal.Release(expectedUnknown); }
                if (actualUnknown != IntPtr.Zero) { Marshal.Release(actualUnknown); }
            }
        }

        private static IntPtr IdentityUnknown(object instance)
        {
            Guid iidIUnknown = new Guid("00000000-0000-0000-C000-000000000046");
            int hr = ((WinRT.IWinRTObject)instance).NativeObject.TryAs(iidIUnknown, out IntPtr unknown);
            Verify.IsTrue(hr >= 0 && unknown != IntPtr.Zero, $"The object has a native IUnknown (HRESULT 0x{hr:X8})");
            return unknown;
        }

        // Runs a test body on the UI thread and turns an unexpected exception into a test failure. RunOnUIThread rethrows
        // on the UI thread, which would end the test host instead of failing the test.
        private static void RunOnUIThreadGuarded(Action body)
        {
            RunOnUIThread.Execute(() =>
            {
                try
                {
                    body();
                }
                catch (Exception e)
                {
                    Verify.Fail("Unexpected exception on the UI thread: " + e);
                }
            });
        }
    }
}