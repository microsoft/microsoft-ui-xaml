// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License. See LICENSE in the project root for license information.

namespace Microsoft.UI.Xaml.Markup.Compiler
{
    internal static class XamlSourceInfoFixer
    {
        public static string ReadMarkup(SourcePos start, SourcePos end, string[] xamlLines)
        {
            int startLine = start.Row - 1;
            int endLine = end.Row - 1;

            System.Text.StringBuilder sb = new System.Text.StringBuilder();

            for (int curLine = startLine; curLine <= endLine; curLine++)
            {
                int startCol = 0;
                int endCol = xamlLines[curLine].Length - 1;
                bool needSubstring = false;
                if (curLine == startLine)
                {
                    needSubstring = true;
                    startCol = start.Col - 1;
                }

                if (curLine == endLine)
                {
                    needSubstring = true;
                    endCol = end.Col - 1;
                }

                string appendString = null;
                if (!needSubstring)
                {
                    appendString = xamlLines[curLine];
                }
                else
                {
                    appendString = xamlLines[curLine].Substring(startCol, endCol - startCol + 1);
                }

                sb.AppendLine(appendString);
            }

            return sb.ToString();
        }

        public static FixedSourceInfo GetFixedSourceInfo(ILineNumberAndErrorInfo element, string[] xamlLines)
        {
            var lineNumberInfo = element.LineNumberInfo;

            int startLine = lineNumberInfo.StartLineNumber - 1;
            int startColumn = lineNumberInfo.StartLinePosition - 2; // Take an additional one off the column info to include the opening '<' in what we strip out

            int endLine = lineNumberInfo.EndLineNumber - 1;

            FixedSourceInfo retInfo = new FixedSourceInfo();

            // The original source info always has the start line number/position as the first character of the element, which is always immediately next to the opening tag.
            // So subtract 1 from the line position to get the position of the opening start tag
            retInfo.StartOpeningTag.Row = lineNumberInfo.StartLineNumber;
            retInfo.StartOpeningTag.Col = lineNumberInfo.StartLinePosition - 1;

            // A self-closing element's end location can point to the next node.
            // Examine its own opening tag, ignoring delimiters inside quoted attribute values.
            char quote = '\0';
            for (int row = startLine; row <= endLine && retInfo.StartClosingTag.Row == 0; row++)
            {
                string line = xamlLines[row];
                for (int col = row == startLine ? startColumn + 1 : 0; col < line.Length; col++)
                {
                    char c = line[col];
                    if (quote != '\0')
                    {
                        if (c == quote)
                        {
                            quote = '\0';
                        }
                    }
                    else if (c == '"' || c == '\'')
                    {
                        quote = c;
                    }
                    else if (c == '>')
                    {
                        retInfo.StartClosingTag.Row = row + 1;
                        retInfo.StartClosingTag.Col = col + 1;
                        retInfo.SelfClosing = col > 0 && line[col - 1] == '/';
                        break;
                    }
                }
            }

            System.Diagnostics.Debug.Assert(retInfo.StartClosingTag.Row != 0);
            if (retInfo.SelfClosing)
            {
                retInfo.EndOpeningTag = retInfo.StartOpeningTag;
                retInfo.EndClosingTag = retInfo.StartClosingTag;
            }
            else
            {
                retInfo.EndOpeningTag.Row = lineNumberInfo.EndLineNumber;
                retInfo.EndOpeningTag.Col = lineNumberInfo.EndLinePosition - 2;

                // XML permits whitespace, including newlines, between the end tag name and '>'.
                for (int row = endLine; row < xamlLines.Length; row++)
                {
                    int col = xamlLines[row].IndexOf('>', row == endLine ? retInfo.EndOpeningTag.Col - 1 : 0);
                    if (col >= 0)
                    {
                        retInfo.EndClosingTag.Row = row + 1;
                        retInfo.EndClosingTag.Col = col + 1;
                        break;
                    }
                }
                System.Diagnostics.Debug.Assert(retInfo.EndClosingTag.Row != 0);
            }
            return retInfo;
        }
    }

    internal class SourcePos
    {
        public int Row;
        public int Col;
    }

    // Getting more detailed info about how a XamlDomObject is specified in markup.  Row and column start from 1, like the original source info
    internal class FixedSourceInfo
    {
        public SourcePos StartOpeningTag = new SourcePos();
        public SourcePos StartClosingTag = new SourcePos();
        public SourcePos EndOpeningTag = new SourcePos();
        public SourcePos EndClosingTag = new SourcePos();

        // Whether the element has an opening and closing tag, or a self-closing tag.  E.g. "<Apple>hi</Apple>" is not self closing, while "<Apple Prop='hi' />" is self-closing.
        public bool SelfClosing;

        // The element's type given in markup, including its unprocessed namespace prefix.  Used to modify the markup with a property set for the default value.
        public string UnprocessedType;
    }
}
