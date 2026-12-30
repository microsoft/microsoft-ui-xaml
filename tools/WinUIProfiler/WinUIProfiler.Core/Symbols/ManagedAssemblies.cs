// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Reflection.Metadata;
using System.Reflection.Metadata.Ecma335;
using WinUIProfiler.Engine.Ingestion;

namespace WinUIProfiler.Engine.Symbols;

// Finds the file of an assembly that a trace has compiled methods of, but no event of its load: the one whose metadata has
// each of these methods in the same row, with the same type and name.
internal static class ManagedAssemblies
{
    // Images are the paths of the process's. Sets the path of each module found; one that files of different names could be
    // stays without.
    internal static void Find(IReadOnlyCollection<ManagedModule> modules, IEnumerable<string> images)
    {
        if (modules.Count == 0)
        {
            return;
        }

        var found = modules.ToDictionary(module => module, _ => new List<string>());
        foreach (var image in images.Where(PeIdentity.IsOnDrive).Distinct(StringComparer.OrdinalIgnoreCase))
        {
            foreach (var module in PeIdentity.ReadImage(image, 0, 0, reader => reader.HasMetadata ? Matches(reader.GetMetadataReader()) : null) ?? [])
            {
                found[module].Add(image);
            }
        }

        foreach (var (module, files) in found)
        {
            if (files.DistinctBy(Path.GetFileName, StringComparer.OrdinalIgnoreCase).Count() == 1)
            {
                module.Path = files[0];
            }
        }

        ManagedModule[] Matches(MetadataReader metadata) =>
            modules.Where(module => module.Methods.TrueForAll(method => Has(metadata, method))).ToArray();
    }

    private static bool Has(MetadataReader metadata, ManagedMethod method)
    {
        if (method.Row > metadata.MethodDefinitions.Count)
        {
            return false;
        }

        var definition = metadata.GetMethodDefinition(MetadataTokens.MethodDefinitionHandle(method.Row));
        return metadata.StringComparer.Equals(definition.Name, method.Name) &&
            TypeName(metadata, definition.GetDeclaringType()) == ManagedNames.WithoutArguments(method.Type);
    }

    private static string TypeName(MetadataReader metadata, TypeDefinitionHandle handle)
    {
        var type = metadata.GetTypeDefinition(handle);
        var name = metadata.GetString(type.Name);
        return type.GetDeclaringType() is { IsNil: false } outer ? $"{TypeName(metadata, outer)}+{name}" :
            type.Namespace.IsNil ? name : $"{metadata.GetString(type.Namespace)}.{name}";
    }
}
