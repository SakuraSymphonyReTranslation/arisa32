package org.dc4engine;

import java.nio.file.Files;
import java.nio.file.Path;
import java.util.Arrays;
import java.util.List;
import java.util.Locale;

public class ReleaseNotesChecks {
    private static int checks;

    private static void check(boolean value, String label) {
        checks++;
        if (!value) throw new AssertionError(label);
    }

    private static boolean requiresDownloadTable(String tag) {
        if (!tag.matches("v[0-9]+\\.[0-9]+\\.[0-9]+(?:[-+].*)?")) return false;
        String[] version = tag.substring(1).split("[-+]", 2)[0].split("\\.");
        int[] firstRequired = {0, 8, 9};
        for (int i = 0; i < firstRequired.length; i++) {
            int comparison = Integer.compare(Integer.parseInt(version[i]), firstRequired[i]);
            if (comparison != 0) return comparison > 0;
        }
        return true;
    }

    private static String[] tableCells(String line) {
        if (line.length() < 2 || !line.startsWith("|") || !line.endsWith("|")) return new String[0];
        return Arrays.stream(line.substring(1, line.length() - 1).split("\\|", -1))
                .map(String::strip).toArray(String[]::new);
    }

    private static void checkDownloadTable(String source, String tag, String language, String label) {
        List<String> lines = source.lines().map(String::strip).toList();
        String[] header = language.equals("id")
                ? new String[]{"Berkas", "Kegunaan"} : new String[]{"File", "Purpose"};
        int start = -1;
        for (int i = 0; i < lines.size(); i++) {
            if (!Arrays.equals(tableCells(lines.get(i)), header)) continue;
            check(start == -1, label + " single download table");
            start = i;
        }
        check(start > 0, label + " two-column download header");
        check(lines.get(start - 1).isBlank(), label + " blank line before table");
        check(start + 4 < lines.size(), label + " complete table");
        String[] separator = tableCells(lines.get(start + 1));
        check(separator.length == 2, label + " two separator cells");
        for (String cell : separator) check(cell.matches(":?-{3,}:?"), label + " Markdown separator");
        String[] assets = {"Arisa32-" + tag + ".apk", "Arisa32-" + tag + "-debug.apk", "SHA256SUMS.txt"};
        String base = "https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/" + tag + "/";
        ReleaseNotes.Content parsed = ReleaseNotes.parse(source, "Fallback");
        for (int i = 0; i < assets.length; i++) {
            String[] cells = tableCells(lines.get(start + 2 + i));
            check(cells.length == 2, label + " two cells for " + assets[i]);
            check(cells[0].equals("[" + assets[i] + "](" + base + assets[i] + ")"),
                    label + " download link for " + assets[i]);
            check(!cells[1].isBlank(), label + " purpose for " + assets[i]);
            check(parsed.body.contains(assets[i] + " (" + base + assets[i] + ")"),
                    label + " app preserves link for " + assets[i]);
            check(parsed.body.contains(cells[1]), label + " app preserves purpose for " + assets[i]);
        }
        check(start + 5 == lines.size() || tableCells(lines.get(start + 5)).length == 0,
                label + " three download rows");
        check(!source.contains("~~"), label + " no strikethrough");
    }

    private static String withoutLanguageSelector(String source) {
        return source.replace("\r\n", "\n").strip().split("\n", 2)[1].strip();
    }

    public static void main(String[] args) throws Exception {
        Locale.setDefault(Locale.JAPAN);
        check(!requiresDownloadTable("v0.8.8"), "Historical notes keep their format");
        for (String tag : new String[]{"v0.8.9", "v0.8.10", "v0.9.0", "v0.10.0", "v1.0.0", "v0.9.0-beta.1"}) {
            check(requiresDownloadTable(tag), "Download table required for " + tag);
        }
        for (String lang : new String[]{"id", "ID", "in"}) check(ReleaseNotes.language(lang).equals("id"), "Indonesian: " + lang);
        for (String lang : new String[]{"en", "jp", "", null}) check(ReleaseNotes.language(lang).equals("en"), "English fallback: " + lang);
        check(ReleaseNotes.url("v0.6.2", "id").endsWith("/v0.6.2/id.md"), "Indonesian URL");
        check(ReleaseNotes.url("v0.7.0-beta.1", "en").endsWith("/v0.7.0-beta.1/en.md"), "Prerelease URL");
        for (String tag : new String[]{null, "", "..", "../v0.6.2", "v1/../../main", "v1%2f", "v1?x", "v1#x", "v1\\x", " v1", "x".repeat(129)}) {
            check(ReleaseNotes.url(tag, "en") == null, "Reject unsafe tag: " + tag);
        }
        String longBody = "- **Portable saves** remain available.\n".repeat(60) + "\nLast paragraph remains readable.";
        ReleaseNotes.Content notes = ReleaseNotes.parse("**Bahasa Indonesia** | [English](en.md)\n\n# Versi baru\n\n" + longBody, "Fallback");
        check(notes.title.equals("Versi baru"), "Localized heading");
        check(!notes.body.contains("Bahasa Indonesia") && !notes.body.contains("Versi baru"), "No selector or duplicate title");
        check(notes.body.length() > 1500 && notes.body.endsWith("Last paragraph remains readable."), "Full long body");
        check(notes.body.contains("• Portable saves remain available."), "Readable bullet and bold");
        notes = ReleaseNotes.parse("[Bahasa Indonesia](id.md) | **English**\n# Update\n## Fixes\nText", "Fallback");
        check(notes.body.equals("Fixes\nText"), "English selector and subheading");
        check(ReleaseNotes.plainText("[Report](https://example.org/report) <https://example.org>").equals("Report (https://example.org/report) https://example.org"), "Keep link destinations");
        check(ReleaseNotes.plainText("`KotoRI_uta02.mpg` and save_folder/slot_1.dat and `a__b**c`").equals("KotoRI_uta02.mpg and save_folder/slot_1.dat and a__b**c"), "Preserve filenames and code");
        check(ReleaseNotes.plainText("save__folder/slot__1.dat __bold__").equals("save__folder/slot__1.dat bold"), "Double underscores in filenames");
        check(ReleaseNotes.plainText("```\n# literal\na__b**c\n```\n").equals("# literal\na__b**c"), "Fenced code");
        check(ReleaseNotes.plainText("**Bold** and _italic_ &amp; text").equals("Bold and italic & text"), "Inline text");
        check(ReleaseNotes.parse(null, "Fallback").title.equals("Fallback"), "Null title fallback");
        check(ReleaseNotes.parse("  ", "Fallback").body.isEmpty(), "Empty notes");
        check(ReleaseNotes.parse("Legacy plain text", "Fallback").body.equals("Legacy plain text"), "Legacy plain notes");
        check(ReleaseNotes.plainText("<!-- internal -->\n# Title\nBody").equals("Title\n\nBody"), "Comments");
        check(ReleaseNotes.parse("# Release\n> [!NOTE]\n> ### Notice\n> Content", "").body.equals("Notice\nContent"), "Quoted GitHub headings and alerts");
        if (args.length > 0) {
            try (var paths = Files.walk(Path.of(args[0]))) {
                for (Path path : paths.filter(p -> p.getFileName().toString().matches("(id|en)\\.md")).toList()) {
                    String source = Files.readString(path);
                    ReleaseNotes.Content release = ReleaseNotes.parse(source, "Fallback");
                    check(!release.title.equals("Fallback"), path + " title");
                    check(!release.body.contains("| **English**") && !release.body.contains("[English]"), path + " selector removed");
                    check(release.body.length() > 200, path + " full content");
                    String lastLine = source.strip().substring(source.strip().lastIndexOf('\n') + 1);
                    check(release.body.endsWith(ReleaseNotes.plainText(lastLine)), path + " final line");
                    String tag = path.getParent().getFileName().toString();
                    if (requiresDownloadTable(tag)) {
                        String language = path.getFileName().toString().replace(".md", "");
                        checkDownloadTable(source, tag, language, path.toString());
                    }
                }
            }
        }
        if (args.length > 1) {
            Path releaseBody = Path.of(args[1]);
            String tag = releaseBody.getFileName().toString().replaceFirst("^release_notes_", "").replaceFirst("\\.md$", "");
            String source = Files.readString(releaseBody);
            checkDownloadTable(source, tag, "id", releaseBody.toString());
            String localized = Files.readString(Path.of(args[0]).resolve(tag).resolve("id.md"));
            check(withoutLanguageSelector(source).equals(withoutLanguageSelector(localized)),
                    releaseBody + " matches Indonesian notes after language selector");
        }
        System.out.println("Release notes checks passed: " + checks);
    }
}
