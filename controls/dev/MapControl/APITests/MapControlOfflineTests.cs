// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Generic;
using System.Runtime.ExceptionServices;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using MUXControlsTestApp.Utilities;
using Windows.Devices.Geolocation;
using WEX.Logging.Interop;
using WEX.TestExecution;
using WEX.TestExecution.Markup;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public class MapControlOfflineTests : ApiTestBase
    {
        [TestMethod]
        public void RetemplatingWithoutABrowserPreservesMapModel()
        {
            var scenario = new OfflineMap(this);
            bool completed = false;
            try
            {
                scenario.ApplyInitialTemplate();
                var first = scenario.Read();
                Verify.AreEqual("InitialContent", first.TemplateRootName, "The first custom visual must be realized.");
                Verify.AreEqual(1, first.LayerCount);
                Verify.AreEqual(1, first.MarkerCount);
                Verify.IsTrue(first.LayerAndMarkerMatch);

                scenario.Configure();
                var configured = scenario.Read();
                Verify.AreEqual("InitialContent", configured.TemplateRootName, "Configuration must take effect before a template replacement.");
                Verify.AreEqual("local-only", configured.ServiceToken);
                Verify.AreEqual(48.5, configured.CenterLatitude);
                Verify.AreEqual(-122.25, configured.CenterLongitude);
                Verify.AreEqual(8.0, configured.Zoom);
                Verify.IsFalse(configured.ControlsVisible);
                Verify.AreEqual(1, configured.LayerCount);
                Verify.AreEqual(1, configured.MarkerCount);
                Verify.IsTrue(configured.LayerAndMarkerMatch);
                Verify.AreEqual(44.0, configured.MarkerLatitude);
                Verify.AreEqual(-120.0, configured.MarkerLongitude);

                scenario.ReplaceTemplate();
                var next = scenario.Read();
                Verify.AreEqual("ReplacementContent", next.TemplateRootName, "Retemplating must replace the first visual.");
                Verify.AreEqual("local-only", next.ServiceToken);
                Verify.AreEqual(48.5, next.CenterLatitude);
                Verify.AreEqual(-122.25, next.CenterLongitude);
                Verify.AreEqual(8.0, next.Zoom);
                Verify.IsFalse(next.ControlsVisible);
                Verify.AreEqual(1, next.LayerCount, "Changing map properties must not discard the layer.");
                Verify.AreEqual(1, next.MarkerCount, "Retemplating must not discard the layer's marker.");
                Verify.IsTrue(next.LayerAndMarkerMatch, "The original layer and marker remain the same objects.");
                Verify.AreEqual(44.0, next.MarkerLatitude, "Retemplating must not change the attached marker's latitude.");
                Verify.AreEqual(-120.0, next.MarkerLongitude, "Retemplating must not change the attached marker's longitude.");
                Verify.AreEqual(0, next.MapEvents, "No click or service error is expected without an active map browser.");

                scenario.ClearConfiguration();
                var cleared = scenario.Read();
                Verify.AreEqual("ReplacementContent", cleared.TemplateRootName);
                Verify.AreEqual(string.Empty, cleared.ServiceToken);
                Verify.IsFalse(cleared.HasCenter);
                Verify.AreEqual(4.0, cleared.Zoom);
                Verify.IsTrue(cleared.ControlsVisible);
                Verify.AreEqual(1, cleared.LayerCount);
                Verify.AreEqual(1, cleared.MarkerCount);
                Verify.IsTrue(cleared.LayerAndMarkerMatch);
                Verify.AreEqual(0, cleared.MapEvents);
                completed = true;
            }
            finally
            {
                try
                {
                    scenario.Dispose();
                }
                catch (Exception error) when (!completed)
                {
                    Log.Warning("Offline map cleanup also failed: " + error);
                }
            }
        }

        [TestMethod]
        public void OfflineLayerEditsPreserveOrderAndOtherLayers()
        {
            var scenario = new LayerEdits();
            RunOnUIThread.Execute(scenario.Run);

            Verify.AreEqual(0, scenario.InitialSecondLayerCount, "New layers do not share the first layer's collection.");
            Verify.AreEqual(2, scenario.AttachedLayerCount);
            Verify.IsTrue(scenario.LayersInExpectedOrder, "Map insertion preserves layer order and identity.");
            Verify.IsTrue(scenario.LayerMembershipPreserved, "Each edit must preserve the attached layer and its sibling.");
            Verify.IsTrue(scenario.PeerBeforeEdits, "The sibling must publish its two markers in order before editing the other layer.");
            Verify.IsTrue(scenario.PeerAfterFirstAppend, "Appending the first marker must not change the sibling's markers.");
            Verify.IsTrue(scenario.FirstAppendedMarkerIsOnlyMember, "Before the second append, the published layer must contain exactly the first marker.");
            Verify.IsTrue(scenario.PeerAfterSecondAppend, "Appending the second marker must not change the sibling's markers.");
            Verify.IsTrue(scenario.InitialAttachedMarkersMatch, "Both appended markers must be published before replacing one.");
            Verify.AreEqual(2, scenario.CountAfterReplace);
            Verify.IsTrue(scenario.ReplacedOnlyFirstMarker, "Replacing a marker does not move or replace its neighbor.");
            Verify.IsTrue(scenario.PeerAfterReplace, "Replacing a marker must not change the sibling's markers.");
            Verify.AreEqual(1, scenario.CountAfterRemove);
            Verify.IsTrue(scenario.SecondMarkerSurvived, "The surviving marker must shift to the first position.");
            Verify.IsTrue(scenario.PeerAfterRemove, "Removing a marker must not change the sibling's markers.");
            Verify.AreEqual(0, scenario.CountAfterClear);
            Verify.IsTrue(scenario.PeerAfterClear, "Clearing one layer's markers must not clear the sibling's markers.");
            Verify.AreEqual(1, scenario.CountAfterReuse);
            Verify.IsTrue(scenario.NewMarkerIsOnlyMember, "Reusing a cleared layer must not resurrect old markers.");
            Verify.IsTrue(scenario.PeerAfterReuse, "Adding to the cleared layer must not change the sibling's markers.");
        }

        [TestMethod]
        public void ClearingMapLayersPreservesMarkersAndAllowsReinsertion()
        {
            var scenario = new LayerReset();
            RunOnUIThread.Execute(scenario.Run);

            Verify.AreEqual(2, scenario.InitialLayerCount);
            Verify.IsTrue(scenario.InitialMembership, "Both prepopulated layers must be present in Layers before clearing.");
            Verify.IsTrue(scenario.FirstPublishedMarkersMatch, "The first published layer must contain both original markers in order before Clear.");
            Verify.IsTrue(scenario.SecondPublishedMarkersMatch, "The second published layer must contain its original marker before Clear.");
            Verify.AreEqual(0, scenario.ClearedLayerCount, "The public Layers collection must be empty after Clear.");
            Verify.IsTrue(scenario.ContentsPreservedAfterClear, "Clear must not remove markers from either retained layer object.");
            Verify.AreEqual(1, scenario.ReinsertedLayerCount, "Only the reinserted layer should be in Layers.");
            Verify.IsTrue(scenario.ReinsertedLayerAndMarkersMatch, "The reinserted layer must expose the same markers in the same order.");
            Verify.IsTrue(scenario.OtherLayerAbsentAndMarkersPreserved, "Reinsertion must neither put the sibling back in Layers nor modify its markers.");
        }

        private sealed class MapSnapshot
        {
            public string TemplateRootName;
            public string ServiceToken;
            public bool HasCenter;
            public double CenterLatitude;
            public double CenterLongitude;
            public double Zoom;
            public bool ControlsVisible;
            public int LayerCount;
            public int MarkerCount;
            public double MarkerLatitude;
            public double MarkerLongitude;
            public bool LayerAndMarkerMatch;
            public int MapEvents;
        }

        private sealed class OfflineMap : IDisposable
        {
            private readonly ApiTestBase _test;
            private MapControl _map;
            private MapElementsLayer _layer;
            private MapIcon _marker;
            private int _mapEvents;

            public OfflineMap(ApiTestBase test)
            {
                _test = test;
            }

            public void ApplyInitialTemplate()
            {
                RunOnUIThread.Execute(() =>
                {
                    // Set the no-browser template before loading the control on the API worker.
                    _map = new MapControl
                    {
                        Template = NoBrowserTemplate("InitialContent"),
                        InteractiveControlsVisible = true
                    };
                    _layer = new MapElementsLayer();
                    _marker = Icon(44.0, -120.0);
                    _layer.MapElements.Add(_marker);
                    _map.Layers.Add(_layer);
                    _map.MapElementClick += OnMapClick;
                    _map.MapServiceErrorOccurred += OnMapError;
                    _test.Content = _map;
                });
                IdleSynchronizer.Wait();
            }

            public void Configure()
            {
                RunOnUIThread.Execute(() =>
                {
                    _map.MapServiceToken = "local-only";
                    _map.Center = Location(48.5, -122.25);
                    _map.ZoomLevel = 8.0;
                    _map.InteractiveControlsVisible = false;
                });
                IdleSynchronizer.Wait();
            }

            public void ReplaceTemplate()
            {
                RunOnUIThread.Execute(() => _map.Template = NoBrowserTemplate("ReplacementContent"));
                IdleSynchronizer.Wait();
            }

            public void ClearConfiguration()
            {
                RunOnUIThread.Execute(() =>
                {
                    _map.MapServiceToken = string.Empty;
                    _map.Center = null;
                    _map.ZoomLevel = 4.0;
                    _map.InteractiveControlsVisible = true;
                });
                IdleSynchronizer.Wait();
            }

            public MapSnapshot Read()
            {
                var snapshot = new MapSnapshot();
                RunOnUIThread.Execute(() =>
                {
                    snapshot.TemplateRootName = VisualTreeHelper.GetChildrenCount(_map) == 0
                        ? null : (VisualTreeHelper.GetChild(_map, 0) as FrameworkElement)?.Name;
                    snapshot.ServiceToken = _map.MapServiceToken;
                    var center = _map.Center;
                    snapshot.HasCenter = center != null;
                    if (center != null)
                    {
                        snapshot.CenterLatitude = center.Position.Latitude;
                        snapshot.CenterLongitude = center.Position.Longitude;
                    }
                    snapshot.Zoom = _map.ZoomLevel;
                    snapshot.ControlsVisible = _map.InteractiveControlsVisible;
                    var layers = _map.Layers;
                    snapshot.LayerCount = layers.Count;
                    var publishedLayer = layers.Count == 1 ? layers[0] as MapElementsLayer : null;
                    if (publishedLayer != null)
                    {
                        var markers = publishedLayer.MapElements;
                        snapshot.MarkerCount = markers.Count;
                        var publishedMarker = markers.Count == 1 ? markers[0] as MapIcon : null;
                        snapshot.LayerAndMarkerMatch = SameLayer(_layer, publishedLayer)
                            && SameMarker(_marker, publishedMarker);
                        var markerPosition = publishedMarker?.Location;
                        if (markerPosition != null)
                        {
                            snapshot.MarkerLatitude = markerPosition.Position.Latitude;
                            snapshot.MarkerLongitude = markerPosition.Position.Longitude;
                        }
                    }
                    snapshot.MapEvents = _mapEvents;
                });
                return snapshot;
            }

            private static ControlTemplate NoBrowserTemplate(string rootName)
            {
                return (ControlTemplate)XamlReader.Load(@"
                    <ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                                     xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                                     xmlns:controls='using:Microsoft.UI.Xaml.Controls'
                                     TargetType='controls:MapControl'>
                        <Border x:Name='" + rootName + @"' />
                    </ControlTemplate>");
            }

            private void OnMapClick(MapControl sender, MapElementClickEventArgs args) => _mapEvents++;
            private void OnMapError(MapControl sender, MapControlMapServiceErrorOccurredEventArgs args) => _mapEvents++;

            public void Dispose()
            {
                ExceptionDispatchInfo failure = null;
                RunOnUIThread.Execute(() =>
                {
                    try
                    {
                        if (_map != null)
                        {
                            _map.MapElementClick -= OnMapClick;
                            _map.MapServiceErrorOccurred -= OnMapError;
                        }
                        _test.Content = null;
                    }
                    catch (Exception error)
                    {
                        failure = ExceptionDispatchInfo.Capture(error);
                    }
                });
                failure?.Throw();
                IdleSynchronizer.Wait();
            }
        }

        private sealed class LayerEdits
        {
            public int InitialSecondLayerCount;
            public int AttachedLayerCount;
            public bool LayersInExpectedOrder;
            public bool LayerMembershipPreserved = true;
            public bool FirstAppendedMarkerIsOnlyMember;
            public bool InitialAttachedMarkersMatch;
            public int CountAfterReplace;
            public bool ReplacedOnlyFirstMarker;
            public int CountAfterRemove;
            public bool SecondMarkerSurvived;
            public int CountAfterClear;
            public int CountAfterReuse;
            public bool NewMarkerIsOnlyMember;
            public bool PeerBeforeEdits;
            public bool PeerAfterFirstAppend;
            public bool PeerAfterSecondAppend;
            public bool PeerAfterReplace;
            public bool PeerAfterRemove;
            public bool PeerAfterClear;
            public bool PeerAfterReuse;

            public void Run()
            {
                var map = new MapControl();
                var peer = new MapElementsLayer();
                var attached = new MapElementsLayer();
                var west = Icon(12.0, -34.0);
                var east = Icon(-23.0, 67.0);
                peer.MapElements.Add(east);
                peer.MapElements.Insert(0, west);
                InitialSecondLayerCount = attached.MapElements.Count;

                map.Layers.Add(peer);
                map.Layers.Insert(0, attached);
                AttachedLayerCount = map.Layers.Count;
                LayersInExpectedOrder = AttachedLayerCount == 2
                    && SameLayer(attached, map.Layers[0])
                    && SameLayer(peer, map.Layers[1]);
                PeerBeforeEdits = PublishedPeerMatches(map, peer, west, east);

                var elements = ReadAttachedLayer(map, attached, peer)?.MapElements;
                if (elements == null)
                {
                    return;
                }
                var first = Icon(35.0, 45.0);
                var second = Icon(55.0, 65.0);
                var replacement = Icon(-16.0, -26.0);
                // Append to the empty layer after inserting it into the map. Each append records
                // an entry used by indexed replacement/removal; inserting a prepopulated layer
                // does not populate that bookkeeping. The prepopulated peer is read-only here.
                elements.Add(first);
                PeerAfterFirstAppend = PublishedPeerMatches(map, peer, west, east);
                elements = ReadAttachedLayer(map, attached, peer)?.MapElements;
                FirstAppendedMarkerIsOnlyMember = elements != null && elements.Count == 1
                    && SameMarker(first, elements[0]);
                if (!FirstAppendedMarkerIsOnlyMember)
                {
                    return;
                }

                elements.Add(second);
                PeerAfterSecondAppend = PublishedPeerMatches(map, peer, west, east);
                elements = ReadAttachedLayer(map, attached, peer)?.MapElements;
                InitialAttachedMarkersMatch = elements != null && elements.Count == 2
                    && SameMarker(first, elements[0]) && SameMarker(second, elements[1]);
                if (!InitialAttachedMarkersMatch)
                {
                    return;
                }

                elements[0] = replacement;
                PeerAfterReplace = PublishedPeerMatches(map, peer, west, east);
                elements = ReadAttachedLayer(map, attached, peer)?.MapElements;
                if (elements == null)
                {
                    return;
                }
                CountAfterReplace = elements.Count;
                ReplacedOnlyFirstMarker = CountAfterReplace == 2
                    && SameMarker(replacement, elements[0])
                    && SameMarker(second, elements[1])
                    && !elements.Contains(first);
                if (!ReplacedOnlyFirstMarker)
                {
                    return;
                }

                elements.RemoveAt(0);
                PeerAfterRemove = PublishedPeerMatches(map, peer, west, east);
                elements = ReadAttachedLayer(map, attached, peer)?.MapElements;
                if (elements == null)
                {
                    return;
                }
                CountAfterRemove = elements.Count;
                SecondMarkerSurvived = CountAfterRemove == 1
                    && SameMarker(second, elements[0])
                    && !elements.Contains(replacement);
                elements.Clear();
                PeerAfterClear = PublishedPeerMatches(map, peer, west, east);
                elements = ReadAttachedLayer(map, attached, peer)?.MapElements;
                if (elements == null)
                {
                    return;
                }
                CountAfterClear = elements.Count;
                elements.Add(first);
                PeerAfterReuse = PublishedPeerMatches(map, peer, west, east);
                elements = ReadAttachedLayer(map, attached, peer)?.MapElements;
                if (elements == null)
                {
                    return;
                }
                CountAfterReuse = elements.Count;
                NewMarkerIsOnlyMember = CountAfterReuse == 1
                    && SameMarker(first, elements[0])
                    && !elements.Contains(second);
            }

            private static bool PublishedPeerMatches(MapControl map, MapElementsLayer peer, MapIcon west, MapIcon east)
            {
                var layers = map.Layers;
                return layers.Count == 2 && SameLayer(peer, layers[1])
                    && ContainsExactly(((MapElementsLayer)layers[1]).MapElements, west, east);
            }

            private MapElementsLayer ReadAttachedLayer(MapControl map, MapElementsLayer attached, MapElementsLayer peer)
            {
                var layers = map.Layers;
                LayerMembershipPreserved = layers.Count == 2
                    && SameLayer(attached, layers[0])
                    && SameLayer(peer, layers[1]);
                return LayerMembershipPreserved ? (MapElementsLayer)layers[0] : null;
            }
        }

        private sealed class LayerReset
        {
            public int InitialLayerCount;
            public bool InitialMembership;
            public bool FirstPublishedMarkersMatch;
            public bool SecondPublishedMarkersMatch;
            public int ClearedLayerCount;
            public bool ContentsPreservedAfterClear;
            public int ReinsertedLayerCount;
            public bool ReinsertedLayerAndMarkersMatch;
            public bool OtherLayerAbsentAndMarkersPreserved;

            public void Run()
            {
                var map = new MapControl();
                var first = new MapElementsLayer();
                var second = new MapElementsLayer();
                var north = Icon(42.0, -89.0);
                var south = Icon(-31.0, 147.0);
                var east = Icon(19.0, 122.0);
                first.MapElements.Add(north);
                first.MapElements.Add(south);
                second.MapElements.Add(east);
                map.Layers.Add(first);
                map.Layers.Add(second);
                var beforeClear = map.Layers;
                InitialLayerCount = beforeClear.Count;
                InitialMembership = InitialLayerCount == 2
                    && SameLayer(first, beforeClear[0])
                    && SameLayer(second, beforeClear[1]);
                if (InitialMembership)
                {
                    FirstPublishedMarkersMatch = ContainsExactly(((MapElementsLayer)beforeClear[0]).MapElements, north, south);
                    SecondPublishedMarkersMatch = ContainsExactly(((MapElementsLayer)beforeClear[1]).MapElements, east);
                }

                // Clear public membership, then reinsert through Layers without realizing a browser.
                map.Layers.Clear();
                ClearedLayerCount = map.Layers.Count;
                ContentsPreservedAfterClear = ContainsExactly(first.MapElements, north, south)
                    && ContainsExactly(second.MapElements, east);

                map.Layers.Add(first);
                var published = map.Layers;
                ReinsertedLayerCount = published.Count;
                ReinsertedLayerAndMarkersMatch = published.Count == 1
                    && SameLayer(first, published[0])
                    && ContainsExactly(((MapElementsLayer)published[0]).MapElements, north, south);
                OtherLayerAbsentAndMarkersPreserved = !published.Contains(second) && ContainsExactly(second.MapElements, east);
            }
        }

        // A vector read can return a different managed wrapper for the same WinRT object.
        // Compare using the concrete projection's ABI identity, not CLR wrapper identity.
        private static bool SameLayer(MapElementsLayer expected, MapLayer actual) =>
            expected != null && expected == (actual as MapElementsLayer);

        private static bool SameMarker(MapIcon expected, MapElement actual) =>
            expected != null && expected == (actual as MapIcon);

        private static bool ContainsExactly(IList<MapElement> actual, params MapIcon[] expected)
        {
            if (actual.Count != expected.Length)
            {
                return false;
            }

            for (int i = 0; i < expected.Length; i++)
            {
                if (!SameMarker(expected[i], actual[i]))
                {
                    return false;
                }
            }

            return true;
        }

        private static MapIcon Icon(double latitude, double longitude) =>
            new MapIcon { Location = Location(latitude, longitude) };

        private static Geopoint Location(double latitude, double longitude) =>
            new Geopoint(new BasicGeoposition { Latitude = latitude, Longitude = longitude });
    }
}
