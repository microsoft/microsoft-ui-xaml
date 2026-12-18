// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    // Providers can be re-created for the same peer. Resolve the real peer to
    // verify its accessible name without depending on provider wrapper identity.
    internal sealed partial class NavigationView41BSelectionPeerResolver : FrameworkElementAutomationPeer
    {
        public NavigationView41BSelectionPeerResolver(FrameworkElement owner) : base(owner)
        {
        }

        public AutomationPeer Resolve(IRawElementProviderSimple provider) => PeerFromProvider(provider);
    }
}
