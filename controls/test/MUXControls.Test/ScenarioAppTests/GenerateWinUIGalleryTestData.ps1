[CmdLetBinding()]
Param(
    [Parameter(mandatory=$true)]
    [string]$InputWinUIGalleryJsonFilePath = "$($env:RepoRoot)\Samples\WinUIGallery\WinUIGallery\SampleSupport\Data\ControlInfoData.json",

    [Parameter(mandatory=$true)]
    [string]$OutputXmlFilePath
)

# This script generates WinUIGalleryTestData.xml from WinUIGallery's ControlInfoData.json
# The xml file is consumed by WinUIGallery test automation to create a test to navigate to each page in the app.

$xcgControlInfo = Get-Content $InputWinUIGalleryJsonFilePath | ConvertFrom-Json

[xml]$doc = New-Object System.Xml.XmlDocument
$root = $doc.CreateElement("Data")
$doc.AppendChild($root) | Out-Null

foreach($group in $xcgControlInfo.Groups)
{
    if($group.Items.Count -gt 0)
    {
        $table = $doc.CreateElement("Table")
        $table.SetAttribute("Id", $group.UniqueId)
        $root.AppendChild($table) | Out-Null

        # Embedded Gallery builds exclude TableView.
        foreach($item in ($group.Items | Where-Object { $_.UniqueId -ne 'TableView' }))
        {
            $row = $doc.CreateElement("Row")
            $row.SetAttribute("Name", $item.UniqueId)
            # TODO 46878098: Quarantine Scrolling/PagerControl via TAEF row metadata
            # instead of a runtime return so /runIgnoredTests can still exercise it.
            if ($group.UniqueId -eq 'Scrolling' -and $item.UniqueId -eq 'PagerControl')
            {
                $row.SetAttribute("Ignore", "true")
            }

            $param = $doc.CreateElement("Parameter")
            $param.SetAttribute("Name", "SectionName")
            $param.InnerText = $group.Title
            $row.AppendChild($param) | Out-Null

            $param = $doc.CreateElement("Parameter")
            $param.SetAttribute("Name", "PageName")
            $param.InnerText = $item.Title
            $row.AppendChild($param) | Out-Null

            $param = $doc.CreateElement("Parameter")
            $param.SetAttribute("Name", "TextOnPage")
            $param.InnerText = $item.Description
            $row.AppendChild($param) | Out-Null

            $table.AppendChild($row) | Out-Null
        }
    }
}

$doc.Normalize()
$doc.Save($OutputXmlFilePath)