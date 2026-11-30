// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Collections.ObjectModel;
using System.ComponentModel;

namespace WinUIProfiler.App.ViewModels;

public sealed class StoryboardRows : ObservableCollection<StoryboardRow>
{
    public void Update(IReadOnlyList<StoryboardRow> next)
    {
        var retained = this.ToDictionary(row => row.StoryboardId);
        var ids = next.Select(row => row.StoryboardId).ToHashSet();
        for (var index = Count - 1; index >= 0; index--)
        {
            if (!ids.Contains(this[index].StoryboardId)) RemoveAt(index);
        }
        for (var index = 0; index < next.Count; index++)
        {
            var value = next[index];
            if (retained.TryGetValue(value.StoryboardId, out var row))
            {
                var position = IndexOf(row);
                if (position != index) Move(position, index);
                row.Update(value);
            }
            else
            {
                Insert(index, value);
            }
        }
    }
}

public sealed class StoryboardRow(ulong storyboardId, string name, string identity, string observation,
    string state, string flags, string operation) : INotifyPropertyChanged
{
    public event PropertyChangedEventHandler? PropertyChanged;
    public ulong StoryboardId { get; } = storyboardId;
    public string Name { get; private set; } = name;
    public string Identity { get; private set; } = identity;
    public string Observation { get; private set; } = observation;
    public string State { get; private set; } = state;
    public string Flags { get; private set; } = flags;
    public string Operation { get; private set; } = operation;
    public string AccessibleName => $"{Name}. {Identity}. {Observation}. {State}. {Flags}. {Operation}";

    public void Update(StoryboardRow next)
    {
        if (Name == next.Name && Identity == next.Identity && Observation == next.Observation
            && State == next.State && Flags == next.Flags && Operation == next.Operation) return;
        Name = next.Name;
        Identity = next.Identity;
        Observation = next.Observation;
        State = next.State;
        Flags = next.Flags;
        Operation = next.Operation;
        PropertyChanged?.Invoke(this, new(string.Empty));
    }
}
