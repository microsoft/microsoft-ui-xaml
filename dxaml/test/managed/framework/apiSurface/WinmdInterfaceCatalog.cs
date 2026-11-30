// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.
#if CSWINRT3_0
using System;
using System.Collections.Generic;
using System.IO;
using System.Reflection;
using System.Reflection.Metadata;
using System.Reflection.PortableExecutable;
using System.Text.RegularExpressions;

namespace Microsoft.UI.Xaml.Tests.Framework.ApiSurface
{
    // CsWinRT 3.0 doesn't project exclusive interfaces, so the sweep reads the feature-gated ones from
    // Microsoft.UI.Xaml.dll's WinMD instead.
    internal sealed class WinmdInterfaceCatalog
    {
        private readonly List<(string Namespace, string Name, HashSet<string> Members)> _interfaces = new List<(string, string, HashSet<string>)>();

        private WinmdInterfaceCatalog(string path)
        {
            using (FileStream stream = File.OpenRead(path))
            using (var peReader = new PEReader(stream))
            {
                MetadataReader reader = peReader.GetMetadataReader(MetadataReaderOptions.None);
                foreach (TypeDefinitionHandle handle in reader.TypeDefinitions)
                {
                    TypeDefinition definition = reader.GetTypeDefinition(handle);
                    if ((definition.Attributes & TypeAttributes.Interface) == 0)
                    {
                        continue;
                    }
                    var members = new HashSet<string>(StringComparer.Ordinal);
                    foreach (MethodDefinitionHandle method in definition.GetMethods())
                    {
                        AddMemberNames(members, reader.GetString(reader.GetMethodDefinition(method).Name));
                    }
                    _interfaces.Add((reader.GetString(definition.Namespace), reader.GetString(definition.Name), members));
                }
            }
        }

        public static WinmdInterfaceCatalog Load(string path)
        {
            if (!File.Exists(path))
            {
                throw new FileNotFoundException("Microsoft.UI.Xaml.dll's WinMD (deployed by test\\CreateTestPayload.ps1) was not found.", path);
            }
            return new WinmdInterfaceCatalog(path);
        }

        // Member names, as the projection names them, declared by the interfaces in the namespace that match 'pattern'.
        public HashSet<string> GetMemberNames(string typeNamespace, Regex pattern)
        {
            var members = new HashSet<string>(StringComparer.Ordinal);
            foreach ((string interfaceNamespace, string name, HashSet<string> interfaceMembers) in _interfaces)
            {
                if (interfaceNamespace == typeNamespace && pattern.IsMatch(name))
                {
                    members.UnionWith(interfaceMembers);
                }
            }
            return members;
        }

        // A WinMD method plus the property or event name it projects to; the projection names setters set_X.
        private static void AddMemberNames(HashSet<string> members, string methodName)
        {
            members.Add(methodName);
            foreach (string prefix in new[] { "get_", "put_", "add_", "remove_" })
            {
                if (methodName.StartsWith(prefix, StringComparison.Ordinal))
                {
                    string memberName = methodName.Substring(prefix.Length);
                    members.Add(memberName);
                    if (prefix == "put_")
                    {
                        members.Add("set_" + memberName);
                    }
                }
            }
        }
    }
}
#endif
