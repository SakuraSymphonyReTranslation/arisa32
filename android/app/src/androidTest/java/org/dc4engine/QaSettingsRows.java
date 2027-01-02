package org.dc4engine;

import android.app.AlertDialog;
import android.widget.ListAdapter;

final class QaSettingsRows {
    private QaSettingsRows() {}

    static int find(AlertDialog dialog, String title) {
        ListAdapter adapter = dialog.getListView().getAdapter();
        StringBuilder actual = new StringBuilder();
        int match = -1;
        for (int i = 0; i < adapter.getCount(); ++i) {
            String label = adapter.getItem(i).toString();
            if (actual.length() > 0) actual.append(", ");
            actual.append(i).append('=').append(label);
            if (!label.equals(title) && !label.startsWith(title + ":")
                    && !label.startsWith(title + "：")) continue;
            if (match >= 0) throw new AssertionError("Duplicate settings row " + title + " in " + actual);
            match = i;
        }
        if (match < 0) throw new AssertionError("Missing settings row " + title + " in " + actual);
        return match;
    }
}
