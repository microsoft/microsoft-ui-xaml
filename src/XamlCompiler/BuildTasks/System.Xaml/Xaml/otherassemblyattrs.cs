// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License. See LICENSE in the project root for license information.

//
// This file specifies various assembly level attributes.
//

using System.Security;

#if TARGETTING35SP1
[assembly:SecurityCritical] //needed to run critical code
#endif
[assembly:System.Windows.Markup.XmlnsDefinition("http://schemas.microsoft.com/winfx/2006/xaml", "System.Windows.Markup")]
