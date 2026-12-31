package org.dc4engine.profile;

import java.io.BufferedReader;
import java.io.DataInputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.io.InputStreamReader;
import java.nio.charset.Charset;
import java.nio.charset.StandardCharsets;
import java.text.Normalizer;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;

/** Native DC4/DC2DM pointer tables and fixed-width DC2PC/DC2TY chapter tables. */
public final class ScenarioTitles {
    private ScenarioTitles() {}

    static String standardTitle(String script, String language, Map<String, String> titles, Map<String, String> translations) {
        if (script == null || script.isEmpty()) return "";
        String key = normalizeScriptKey(script);
        if (!"jp".equalsIgnoreCase(language) && translations != null) {
            String byScript = translations.get(key);
            if (byScript != null && !byScript.isEmpty()) return byScript;
        }
        String title = titles == null ? null : titles.get(key);
        if (title == null || title.isEmpty()) return script;
        if ("jp".equalsIgnoreCase(language) || translations == null) return title;
        String translation = translations.get(title);
        return translation != null && !translation.isEmpty() ? translation : title;
    }

    /** Normalizes a decoded MES scenario caption without touching raw Shift-JIS bytes. */
    public static String cleanDecodedCaption(String raw) {
        if (raw == null) return "";
        String text = raw.trim();
        if (text.isEmpty()) return "";
        if (hasLatinLetter(text) && text.indexOf('_') >= 0) {
            text = text.replace('_', ' ').trim();
        }
        return text;
    }

    private static boolean hasLatinLetter(String text) {
        for (int i = 0; i < text.length(); ++i) {
            char c = text.charAt(i);
            if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) return true;
        }
        return false;
    }

    private static String normalizeScriptKey(String script) {
        String key = script.trim().toLowerCase(Locale.ROOT);
        return key.endsWith(".mes") ? key.substring(0, key.length() - 4) : key;
    }

    private static boolean looksLikeScriptKey(String text) {
        if (text == null || text.isEmpty()) return false;
        for (int i = 0; i < text.length(); ++i) {
            char c = text.charAt(i);
            boolean ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')
                    || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.';
            if (!ok) return false;
        }
        return text.indexOf('_') >= 0 || text.toLowerCase(Locale.ROOT).endsWith(".mes");
    }

    static String dc4Title(String script, String language, Map<String, String> titles, Map<String, String> translations) {
        if (script == null || script.isEmpty()) return "";
        String key = script.toLowerCase(Locale.ROOT);
        if (key.endsWith(".mes")) key = key.substring(0, key.length() - 4);
        String jpTitle = titles == null ? null : titles.get(key);
        String resolved = standardTitle(script, language, titles, translations);
        if ("id".equalsIgnoreCase(language) && "Ｄ．Ｃ．".equals(jpTitle)
                && Normalizer.normalize(resolved, Normalizer.Form.NFKC)
                        .matches("D\\.C\\.(?:\\s*/\\s*D\\.C\\.)+")) {
            return "D.C.";
        }
        return resolved;
    }

    public static List<File> collectIniCandidates(File base, File parent, File overlayDir, String language) {
        List<File> dirs = new ArrayList<>();
        if (overlayDir != null) dirs.add(overlayDir);
        String[] subs = "id".equalsIgnoreCase(language)
                ? new String[]{"id_Data", "id_data", "ID_DATA"}
                : "en".equalsIgnoreCase(language)
                        ? new String[]{"eng_data", "eng_Data", "ENG_DATA", "en_Data", "en_data"}
                        : new String[0];
        for (String sub : subs) {
            if (base != null) dirs.add(new File(base, sub));
            if (parent != null) dirs.add(new File(parent, sub));
        }
        if ("id".equalsIgnoreCase(language)) {
            if (base != null) dirs.add(base);
            if (parent != null) dirs.add(parent);
        }
        List<File> files = new ArrayList<>();
        for (File dir : dirs) {
            files.add(new File(dir, "scenario_titles.ini"));
            files.add(new File(dir, "scenario.ini"));
        }
        return files;
    }

    public static void parseScenarioIni(File iniFile, String language, Map<String, String> out) {
        if (iniFile == null || !iniFile.isFile() || out == null || "jp".equalsIgnoreCase(language)) return;
        boolean targetId = "id".equalsIgnoreCase(language);
        String langKey = targetId ? "id=" : "en=";
        String altLangSection = targetId ? "[ScenarioTitles_ID]" : "[ScenarioTitles_EN]";
        try (BufferedReader reader = new BufferedReader(new InputStreamReader(
                new FileInputStream(iniFile), detectIniCharset(iniFile)))) {
            String line;
            String curJp = null, curEn = null, curScript = null;
            boolean keyValueSection = false;
            while ((line = reader.readLine()) != null) {
                if (!line.isEmpty() && line.charAt(0) == '\uFEFF') line = line.substring(1);
                line = line.trim();
                if (line.isEmpty() || line.startsWith(";") || line.startsWith("#")) continue;
                if (line.startsWith("[")) {
                    curJp = null;
                    curEn = null;
                    curScript = null;
                    keyValueSection = line.equalsIgnoreCase("[ScenarioTitles]")
                            || line.equalsIgnoreCase(altLangSection);
                    if (!keyValueSection && line.endsWith("]")) {
                        String sec = line.substring(1, line.length() - 1).trim();
                        if (looksLikeScriptKey(sec)) curScript = normalizeScriptKey(sec);
                    }
                    continue;
                }
                if (keyValueSection) {
                    putIniPair(line, out);
                    continue;
                }
                if (line.startsWith("jp=")) curJp = line.substring(3).trim();
                else if (line.startsWith("script=")) curScript = normalizeScriptKey(line.substring(7));
                else if (targetId && line.startsWith("en=")) curEn = line.substring(3).trim();
                else if (line.startsWith(langKey)) {
                    String value = line.substring(langKey.length()).trim();
                    putLocalizedTarget(out, value, curJp, curEn, curScript);
                }
            }
        } catch (Throwable ignored) {}
    }

    private static void putLocalizedTarget(Map<String, String> out, String value,
                                           String jp, String en, String script) {
        if (value == null || value.isEmpty()) return;
        if (jp != null && !jp.isEmpty()) out.put(jp, value);
        if (en != null && !en.isEmpty()) out.put(en, value);
        if (script != null && !script.isEmpty()) out.put(script, value);
    }

    private static void putIniPair(String line, Map<String, String> out) {
        int eq = line.indexOf('=');
        if (eq <= 0) return;
        String key = line.substring(0, eq).trim();
        String tr = line.substring(eq + 1).trim();
        if (key.isEmpty() || tr.isEmpty()) return;
        out.put(key, tr);
        if (looksLikeScriptKey(key)) out.put(normalizeScriptKey(key), tr);
    }

    private static Charset detectIniCharset(File iniFile) throws IOException {
        byte[] bom = new byte[3];
        int read;
        try (FileInputStream probe = new FileInputStream(iniFile)) {
            read = probe.read(bom);
        }
        if (read >= 2 && (bom[0] & 0xFF) == 0xFF && (bom[1] & 0xFF) == 0xFE) return StandardCharsets.UTF_16LE;
        if (read >= 2 && (bom[0] & 0xFF) == 0xFE && (bom[1] & 0xFF) == 0xFF) return StandardCharsets.UTF_16BE;
        return StandardCharsets.UTF_8;
    }
    private static int u32(byte[] b, int p) {
        return (b[p] & 255) | (b[p+1] & 255) << 8 | (b[p+2] & 255) << 16 | (b[p+3] & 255) << 24;
    }
    private static String string(byte[] b, int p, int limit, Charset charset) {
        if (p < 0 || p >= b.length) return "";
        int end = p;
        while (end < b.length && end - p < limit && b[end] != 0) ++end;
        if (end == b.length || end - p == limit) return "";
        return new String(b, p, end-p, charset).trim();
    }
    private static boolean prefix(byte[] b, int p, String prefix) {
        if (p > b.length - prefix.length()) return false;
        for (int i = 0; i < prefix.length(); ++i)
            if ((b[p+i] | 32) != (prefix.charAt(i) | 32)) return false;
        return true;
    }
    private static boolean scriptStart(byte[] b, int p) {
        // Most executable bytes (especially zero padding) cannot start a name.
        // Filter them before allocating strings or running any text decoder.
        switch (b[p] | 32) {
            case 'a': return prefix(b,p,"as_");
            case 'd': return prefix(b,p,"dc4_") || prefix(b,p,"dc3pp_") || prefix(b,p,"ds_") || prefix(b,p,"dd_");
            case 'm': return prefix(b,p,"mar_");
            case 'f': return prefix(b,p,"fst_") || prefix(b,p,"fd_");
            case 's': return prefix(b,p,"snd_") || prefix(b,p,"sin_") || prefix(b,p,"suc") || prefix(b,p,"set_");
            case 't': return prefix(b,p,"trd_") || prefix(b,p,"ty_");
            case 'h': return prefix(b,p,"hyd_");
            case 'w': return prefix(b,p,"wy_");
            case '1': case '2': case '3': return prefix(b,p+1,"ind_");
            default: return false;
        }
    }
    private static boolean japanese(String value) {
        for (int i = 0; i < value.length(); ++i) {
            char c = value.charAt(i);
            if (c >= '\u3040' && c <= '\u30ff' || c >= '\u4e00' && c <= '\u9fff') return true;
        }
        return false;
    }
    private static boolean tyScript(String name) {
        return name.startsWith("hyd_") || name.startsWith("set_") || name.startsWith("ty_");
    }
    private static boolean inlineNamePadding(byte[] bytes, int offset, int length) {
        if (offset > bytes.length - 256) return false;
        for (int i = length; i < 256; ++i) if (bytes[offset + i] != 0) return false;
        return true;
    }
    public static Map<String, String> readExe(File exe) throws IOException {
        Map<String, String> titles = new HashMap<>();
        if (exe.length() > 32 * 1024 * 1024) return titles;
        byte[] b = new byte[(int)exe.length()];
        try (DataInputStream in = new DataInputStream(new FileInputStream(exe))) { in.readFully(b); }
        if (b.length < 64 || b[0] != 'M' || b[1] != 'Z') return titles;
        int pe = u32(b, 60);
        if (pe < 0 || pe > b.length-56 || u32(b, pe) != 0x4550) return titles;
        int count = (b[pe+6] & 255) | (b[pe+7] & 255) << 8;
        int size = (b[pe+20] & 255) | (b[pe+21] & 255) << 8;
        int sections = pe + 24 + size, base = u32(b, pe+52);
        if (count > 96 || sections > b.length - count * 40) return titles;
        Map<Integer, String> scripts = new HashMap<>();
        Charset sjis = Charset.forName("windows-31j");
        for (int i = 0; i < b.length; ++i) {
            if (i > 0 && b[i-1] != 0) continue;
            if (!scriptStart(b,i)) continue;
            String name = string(b, i, 64, StandardCharsets.US_ASCII).toLowerCase(Locale.ROOT);
            if (name.matches("as_[a-z0-9_]+")) {
                // DCAS.exe stores fixed 120-byte records: 60-byte script stem + 60-byte Shift-JIS title.
                String dcasTitle = string(b, i + 60, 60, sjis);
                if (japanese(dcasTitle)) titles.put(name, dcasTitle);
                continue;
            }
            if (!name.matches("(?:(?:dc4|dc3pp|ds|fd|wy|dd)_[a-z0-9_]+|(?:mar|sin)_[0-9]{4}_[a-z][0-9]+|suc[0-9]{2}_[0-9]{4}_[a-z0-9_]+|(?:fst|snd|trd|[123]ind|hyd|set|ty)_[a-z0-9_]+)")) continue;
            for (int s = 0; s < count; ++s) {
                int off = sections+s*40, raw = u32(b, off+20), bytes = u32(b, off+16);
                if (raw >= 0 && bytes >= 0 && i >= raw && (long)i < (long)raw + bytes)
                    scripts.put(base + u32(b, off+12) + i - raw, name);
            }
            // Classic inline records include a four-byte field after the name.
            String title = string(b, i+260, 256, sjis);
            if (!name.startsWith("ds_") && !name.startsWith("fd_") && !name.startsWith("dc3pp_") && !name.startsWith("wy_") && !name.startsWith("dd_") && !dmScript(name) && (!tyScript(name) || inlineNamePadding(b, i, name.length()))
                    && japanese(title)) titles.put(name, title);
        }
        if (scripts.isEmpty()) return titles;
        for (int i = 0; i <= b.length-8; i += 4) {
            String name = scripts.get(u32(b, i));
            if (name == null || tyScript(name)) continue;
            long va = Integer.toUnsignedLong(u32(b, i+4));
            for (int s = 0; s < count; ++s) {
                int off = sections+s*40;
                long delta = va - Integer.toUnsignedLong(base) - Integer.toUnsignedLong(u32(b, off+12));
                if (delta < 0 || delta >= Integer.toUnsignedLong(u32(b, off+16))) continue;
                long raw = Integer.toUnsignedLong(u32(b, off+20)) + delta;
                if (raw >= b.length) continue;
                String title = string(b, (int)raw, 256, sjis);
                if (japanese(title) || name.startsWith("dc4_") && title.matches("[Ａ-Ｚａ-ｚ][Ａ-Ｚａ-ｚ０-９．　]*")
                        || (dmScript(name) || name.startsWith("ds_") || name.startsWith("fd_")
                                || name.startsWith("dc3pp_") || name.startsWith("wy_") || name.startsWith("dd_"))
                                && title.matches("[A-Za-z][A-Za-z0-9 ,.!?'#():/\\-]{2,150}"))
                    titles.put(name, title);
            }
        }
        return titles;
    }
    private static boolean dmScript(String name) {
        return name.startsWith("mar_") || name.startsWith("sin_") || name.startsWith("suc");
    }
}
