// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.
using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;

namespace XamlGen.Templates.ModernIDL
{
    public static class ClassDefinitionExtensions
    {
        public static string GetRuntimeClassString(this OM.ClassDefinition def)
        {
            // Keep the shipped class sealed when the composable constructor is disabled.
            if (OM.VelocityFeatures.IsVelocityVersion(def.IdlClassInfo.ComposableActivationVersion) &&
                OM.VelocityFeatures.GetFeatureName(def.IdlClassInfo.ComposableActivationVersion) == "Feature_ExperimentalApi")
            {
                return $"#ifdef MUX_PRERELEASE{Environment.NewLine}unsealed{Environment.NewLine}#endif{Environment.NewLine}runtimeclass";
            }

            return def.IdlClassInfo.IsSealed ? "runtimeclass" : "unsealed runtimeclass";
        }
    }
}
