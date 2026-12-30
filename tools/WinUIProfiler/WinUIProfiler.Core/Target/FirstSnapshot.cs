// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using WinUIProfiler.Contracts;

namespace WinUIProfiler.Engine.Target;

// A snapshot reads the composition tree from the visual WinUI gives out for the root element. WinUI connects that visual
// to the others when it draws the next frame, so the first snapshot of an app has this one composition node only.
internal static class FirstSnapshot
{
    private const int FullTreeNodes = 2;
    private const int Retries = 2;
    // Time for the app to draw a few frames.
    private static readonly TimeSpan Pause = TimeSpan.FromMilliseconds(100);

    // Takes a snapshot, and another one while the composition tree is missing. An app that really has one composition
    // node, or draws no frame, gets the last one.
    internal static async Task<TreeSnapshotDocument> TakeAsync(Func<Task<TreeSnapshotDocument>> take, CancellationToken token)
    {
        var snapshot = await take().ConfigureAwait(false);
        for (var retry = 0; retry < Retries && snapshot.CompositionNodes.Count < FullTreeNodes; retry++)
        {
            await Task.Delay(Pause, token).ConfigureAwait(false);
            snapshot = await take().ConfigureAwait(false);
        }

        return snapshot;
    }
}
