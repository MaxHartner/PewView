using System.Net;
using System.Text;
using System.Text.RegularExpressions;

namespace PewView.Core;

public sealed record HtmlPreviewModel(
    bool IsEmpty,
    string? PageTitle,
    IReadOnlyList<XmlPreviewLine> Lines);

public static partial class HtmlPreviewBuilder
{
    private const int MaxReadCharacters = 256 * 1024;
    private const int MaxTitleDisplayLength = 18;
    private const int MaxTagLength = 13;

    private static readonly HashSet<string> PreferredSemanticTags = new(StringComparer.OrdinalIgnoreCase)
    {
        "header", "nav", "main", "section", "article", "aside", "footer",
        "form", "table", "canvas", "video", "audio", "dialog", "details",
        "h1", "h2", "ul", "ol", "img", "figure", "button", "body", "head"
    };

    private static readonly HashSet<string> SkipInnerTags = new(StringComparer.OrdinalIgnoreCase)
    {
        "html", "script", "style", "meta", "link", "br", "hr", "wbr"
    };

    private sealed record DiscoveredHtmlTag(string Name, int Depth, bool SelfClosing, int Order);

    public static bool HasRenderableTags(string filePath)
    {
        if (!File.Exists(filePath))
        {
            return false;
        }

        using var reader = new StreamReader(filePath, Encoding.UTF8, detectEncodingFromByteOrderMarks: true);
        var buffer = new char[MaxReadCharacters];
        var read = reader.ReadBlock(buffer, 0, buffer.Length);
        var content = new string(buffer, 0, read);
        if (string.IsNullOrWhiteSpace(content))
        {
            return false;
        }

        var (_, tags) = ScanHtmlTags(content);
        return tags.Count > 0;
    }

    public static HtmlPreviewModel BuildFromFile(string filePath, int maxInnerTags = 3)
    {
        ArgumentException.ThrowIfNullOrWhiteSpace(filePath);
        if (!File.Exists(filePath))
        {
            throw new FileNotFoundException("The HTML file could not be found.", filePath);
        }

        using var reader = new StreamReader(filePath, Encoding.UTF8, detectEncodingFromByteOrderMarks: true);
        var buffer = new char[MaxReadCharacters];
        var read = reader.ReadBlock(buffer, 0, buffer.Length);
        return BuildFromContent(new string(buffer, 0, read), maxInnerTags);
    }

    public static HtmlPreviewModel BuildFromContent(string content, int maxInnerTags = 3)
    {
        if (string.IsNullOrWhiteSpace(content))
        {
            return new HtmlPreviewModel(
                IsEmpty: true,
                PageTitle: null,
                Lines: [new XmlPreviewLine("<!-- empty -->", 0, XmlPreviewLineKind.Comment, 0)]);
        }

        var title = ExtractHeadline(content);
        var (hasDoctype, tags) = ScanHtmlTags(content);

        if (tags.Count == 0)
        {
            var fallback = new List<XmlPreviewLine>();
            if (hasDoctype)
            {
                fallback.Add(new XmlPreviewLine("<!doctype>", 0, XmlPreviewLineKind.Declaration, 0));
            }

            fallback.Add(new XmlPreviewLine("<!-- no tags -->", 0, XmlPreviewLineKind.Comment, 0));
            return new HtmlPreviewModel(IsEmpty: true, PageTitle: title, Lines: fallback);
        }

        var root = tags[0];
        var candidates = DeduplicateInnerTags(tags, root.Name);

        if (candidates.Count == 0)
        {
            var clampedRoot = XmlPreviewBuilder.ClampTagName(root.Name, MaxTagLength);
            if (root.SelfClosing)
            {
                return new HtmlPreviewModel(
                    IsEmpty: false,
                    PageTitle: title,
                    Lines: [new XmlPreviewLine(clampedRoot, 0, XmlPreviewLineKind.SelfClosingTag, 0)]);
            }

            return new HtmlPreviewModel(
                IsEmpty: false,
                PageTitle: title,
                Lines:
                [
                    new XmlPreviewLine(clampedRoot, 0, XmlPreviewLineKind.OpenTag, 0),
                    new XmlPreviewLine(clampedRoot, 0, XmlPreviewLineKind.CloseTag, 0)
                ]);
        }

        var limit = Math.Clamp(maxInnerTags, 1, 3);
        var sampled = SampleHtmlTags(candidates, limit, ComputeSeed(root.Name, title, content.Length, candidates));

        var lines = new List<XmlPreviewLine>
        {
            new(XmlPreviewBuilder.ClampTagName(root.Name, MaxTagLength), 0, XmlPreviewLineKind.OpenTag, 0)
        };

        for (var i = 0; i < sampled.Count; i++)
        {
            var tag = sampled[i];
            var indent = Math.Clamp(tag.Depth, 1, 2);
            var maxLen = indent == 2 ? MaxTagLength - 2 : MaxTagLength;
            lines.Add(new XmlPreviewLine(
                XmlPreviewBuilder.ClampTagName(tag.Name, maxLen),
                indent,
                tag.SelfClosing ? XmlPreviewLineKind.SelfClosingTag : XmlPreviewLineKind.OpenTag,
                i + 1));
        }

        lines.Add(new XmlPreviewLine(
            XmlPreviewBuilder.ClampTagName(root.Name, MaxTagLength),
            0,
            XmlPreviewLineKind.CloseTag,
            0));

        return new HtmlPreviewModel(IsEmpty: false, PageTitle: title, Lines: lines);
    }

    private static string? ExtractHeadline(string content)
    {
        var titleMatch = TitleRegex().Match(content);
        var raw = titleMatch.Success ? titleMatch.Groups[1].Value : null;
        if (string.IsNullOrWhiteSpace(raw))
        {
            var h1Match = H1Regex().Match(content);
            if (h1Match.Success)
            {
                raw = StripTagsRegex().Replace(h1Match.Groups[1].Value, " ");
            }
        }

        if (string.IsNullOrWhiteSpace(raw))
        {
            return null;
        }

        var decoded = WebUtility.HtmlDecode(raw);
        var normalized = WhitespaceRegex().Replace(decoded, " ").Trim();
        if (string.IsNullOrEmpty(normalized))
        {
            return null;
        }

        return normalized.Length <= MaxTitleDisplayLength
            ? normalized
            : string.Concat(normalized.AsSpan(0, MaxTitleDisplayLength - 1), "…");
    }

    private static (bool HasDoctype, List<DiscoveredHtmlTag> Tags) ScanHtmlTags(string content)
    {
        var tags = new List<DiscoveredHtmlTag>(64);
        var hasDoctype = false;
        var depth = 0;
        var i = 0;
        var len = content.Length;

        while (i < len)
        {
            var lt = content.IndexOf('<', i);
            if (lt < 0 || lt + 1 >= len)
            {
                break;
            }

            if (content[lt + 1] == '?')
            {
                var endPi = content.IndexOf("?>", lt + 2, StringComparison.Ordinal);
                i = endPi >= 0 ? endPi + 2 : len;
                continue;
            }

            if (content[lt + 1] == '!')
            {
                if (lt + 4 <= len && content.AsSpan(lt, 4).Equals("<!--", StringComparison.Ordinal))
                {
                    var endComment = content.IndexOf("-->", lt + 4, StringComparison.Ordinal);
                    i = endComment >= 0 ? endComment + 3 : len;
                }
                else
                {
                    if (lt + 9 <= len && content.AsSpan(lt, 9).Equals("<!doctype", StringComparison.OrdinalIgnoreCase))
                    {
                        hasDoctype = true;
                    }

                    var endDecl = content.IndexOf('>', lt + 2);
                    i = endDecl >= 0 ? endDecl + 1 : len;
                }

                continue;
            }

            if (content[lt + 1] == '/')
            {
                var endClose = content.IndexOf('>', lt + 2);
                if (depth > 0)
                {
                    depth--;
                }

                i = endClose >= 0 ? endClose + 1 : len;
                continue;
            }

            var nameStart = lt + 1;
            if (!char.IsLetter(content[nameStart]))
            {
                i = lt + 1;
                continue;
            }

            var nameEnd = nameStart + 1;
            while (nameEnd < len && (char.IsLetterOrDigit(content[nameEnd]) || content[nameEnd] is '-' or '_' or ':'))
            {
                nameEnd++;
            }

            var tagName = content[nameStart..nameEnd].ToLowerInvariant();
            var tagClose = FindTagClose(content, nameEnd);
            if (tagClose < 0)
            {
                if (nameEnd < len)
                {
                    tags.Add(new DiscoveredHtmlTag(tagName, depth, SelfClosing: false, Order: tags.Count));
                }
                break;
            }

            var selfClosing = tagClose > lt && content[tagClose - 1] == '/';
            tags.Add(new DiscoveredHtmlTag(tagName, depth, selfClosing, Order: tags.Count));

            if (tagName is "script" or "style")
            {
                var closeNeedle = $"</{tagName}";
                var endBlock = content.IndexOf(closeNeedle, tagClose + 1, StringComparison.OrdinalIgnoreCase);
                if (endBlock >= 0)
                {
                    var closeEnd = content.IndexOf('>', endBlock + closeNeedle.Length);
                    i = closeEnd >= 0 ? closeEnd + 1 : len;
                    continue;
                }
            }

            if (!selfClosing && tagName is not ("meta" or "link" or "img" or "br" or "hr" or "input"))
            {
                depth++;
            }

            i = tagClose + 1;
        }

        return (hasDoctype, tags);
    }

    private static int FindTagClose(string content, int startIndex)
    {
        char quote = '\0';
        for (var i = startIndex; i < content.Length; i++)
        {
            var c = content[i];
            if (quote != '\0')
            {
                if (c == quote)
                {
                    quote = '\0';
                }
                continue;
            }

            if (c is '"' or '\'')
            {
                quote = c;
                continue;
            }

            if (c == '>')
            {
                return i;
            }

            if (c == '<')
            {
                return -1;
            }
        }

        return -1;
    }

    private static List<DiscoveredHtmlTag> DeduplicateInnerTags(List<DiscoveredHtmlTag> tags, string rootName)
    {
        var seen = new HashSet<string>(StringComparer.OrdinalIgnoreCase) { rootName };
        var result = new List<DiscoveredHtmlTag>();

        for (var i = 1; i < tags.Count; i++)
        {
            var tag = tags[i];
            if (SkipInnerTags.Contains(tag.Name))
            {
                continue;
            }

            if (seen.Add(tag.Name))
            {
                result.Add(tag);
            }
        }

        return result;
    }

    private static List<DiscoveredHtmlTag> SampleHtmlTags(
        List<DiscoveredHtmlTag> candidates,
        int count,
        int seed)
    {
        if (candidates.Count <= count)
        {
            return candidates;
        }

        var semantic = candidates.Where(t => PreferredSemanticTags.Contains(t.Name) && t.Name.Length <= MaxTagLength).ToList();
        var pool = semantic.Count >= count ? semantic : candidates;

        var indices = Enumerable.Range(0, pool.Count).ToList();
        var rng = new Random(seed);
        for (var i = indices.Count - 1; i > 0; i--)
        {
            var j = rng.Next(i + 1);
            (indices[i], indices[j]) = (indices[j], indices[i]);
        }

        return indices
            .Take(count)
            .Select(idx => pool[idx])
            .OrderBy(t => t.Order)
            .ToList();
    }

    private static int ComputeSeed(string rootName, string? title, int contentLength, List<DiscoveredHtmlTag> candidates)
    {
        unchecked
        {
            var hash = (int)2166136261;
            hash = (hash ^ contentLength) * 16777619;
            foreach (var ch in rootName)
            {
                hash = (hash ^ ch) * 16777619;
            }

            if (title is not null)
            {
                foreach (var ch in title)
                {
                    hash = (hash ^ ch) * 16777619;
                }
            }

            var limit = Math.Min(candidates.Count, 24);
            for (var i = 0; i < limit; i++)
            {
                foreach (var ch in candidates[i].Name)
                {
                    hash = (hash ^ ch) * 16777619;
                }
            }

            return hash;
        }
    }

    [GeneratedRegex(@"<title\b[^>]*>(.*?)</title>", RegexOptions.IgnoreCase | RegexOptions.Singleline)]
    private static partial Regex TitleRegex();

    [GeneratedRegex(@"<h1\b[^>]*>(.*?)</h1>", RegexOptions.IgnoreCase | RegexOptions.Singleline)]
    private static partial Regex H1Regex();

    [GeneratedRegex(@"<[^>]+>")]
    private static partial Regex StripTagsRegex();

    [GeneratedRegex(@"\s+")]
    private static partial Regex WhitespaceRegex();
}
