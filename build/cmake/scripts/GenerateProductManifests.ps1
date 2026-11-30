# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

param(
    [Parameter(Mandatory)][string]$Template,
    [Parameter(Mandatory)][string]$Registrations,
    [Parameter(Mandatory)][string]$Manifest,
    [Parameter(Mandatory)][string]$Fragment
)

$ErrorActionPreference = 'Stop'
$namespaceUri = 'http://schemas.microsoft.com/appx/manifest/foundation/windows10'

$registrationDocument = [Xml.XmlDocument]::new()
$registrationDocument.PreserveWhitespace = $true
$registrationDocument.Load($Registrations)
$registrationNamespace = [Xml.XmlNamespaceManager]::new($registrationDocument.NameTable)
$registrationNamespace.AddNamespace('ns', $namespaceUri)
$extensionNodes = @(
    $registrationDocument.SelectNodes('/ns:Data/ns:Extension', $registrationNamespace)
)

$manifestDocument = [Xml.XmlDocument]::new()
$manifestDocument.PreserveWhitespace = $true
$manifestDocument.Load($Template)
$manifestNamespace = [Xml.XmlNamespaceManager]::new($manifestDocument.NameTable)
$manifestNamespace.AddNamespace('ns', $namespaceUri)
$extensions = $manifestDocument.SelectSingleNode(
    '/ns:Package/ns:Extensions',
    $manifestNamespace
)
if (!$extensions) {
    throw "Manifest Extensions element was not found: $Template"
}
$extensions.RemoveAll()
foreach ($node in $extensionNodes) {
    [void]$extensions.AppendChild($manifestDocument.ImportNode($node, $true))
}

$fragmentDocument = [Xml.XmlDocument]::new()
[void]$fragmentDocument.AppendChild(
    $fragmentDocument.CreateXmlDeclaration('1.0', 'utf-8', $null)
)
$fragmentRoot = $fragmentDocument.CreateElement('Fragment', $namespaceUri)
[void]$fragmentDocument.AppendChild($fragmentRoot)
$fragmentExtensions = $fragmentDocument.CreateElement('Extensions', $namespaceUri)
[void]$fragmentRoot.AppendChild($fragmentExtensions)
foreach ($node in $extensionNodes) {
    [void]$fragmentExtensions.AppendChild(
        $fragmentDocument.ImportNode($node, $true)
    )
}

$utf8 = [Text.UTF8Encoding]::new($false)
foreach ($item in @(
    @{ Document = $manifestDocument; Path = $Manifest },
    @{ Document = $fragmentDocument; Path = $Fragment }
)) {
    [IO.Directory]::CreateDirectory(
        [IO.Path]::GetDirectoryName($item.Path)
    ) | Out-Null
    $settings = [Xml.XmlWriterSettings]::new()
    $settings.Encoding = $utf8
    $settings.Indent = $true
    $settings.NewLineChars = "`r`n"
    $settings.NewLineHandling = [Xml.NewLineHandling]::Replace
    $writer = [Xml.XmlWriter]::Create($item.Path, $settings)
    try {
        $item.Document.Save($writer)
    }
    finally {
        $writer.Dispose()
    }
}
