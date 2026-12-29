package org.dc4engine;

import android.content.Context;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.StateListDrawable;
import android.os.Build;
import android.text.Editable;
import android.text.InputFilter;
import android.text.InputType;
import android.text.TextWatcher;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.View;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputConnection;
import android.view.inputmethod.InputConnectionWrapper;
import android.widget.EditText;
import android.widget.LinearLayout;

final class BridgeCodeFields extends LinearLayout {
    private final EditText[] boxes = new EditText[4];
    private boolean updating;
    private final Runnable changed;

    BridgeCodeFields(Context context, String label, Runnable changed, Runnable submit) {
        super(context);
        this.changed = changed;
        setOrientation(HORIZONTAL);
        setLayoutDirection(LAYOUT_DIRECTION_LTR);
        for (int i = 0; i < boxes.length; i++) {
            EditText box = new Box(context, i);
            boxes[i] = box;
            box.setContentDescription(label + " " + (i + 1) + " / 4");
            box.setHint("0000");
            box.setSingleLine(true);
            box.setInputType(InputType.TYPE_CLASS_NUMBER);
            box.setSaveEnabled(false);
            box.setSelectAllOnFocus(true);
            box.setTextColor(ArisaUi.TEXT);
            box.setHintTextColor(ArisaUi.MUTED);
            box.setTextSize(18);
            box.setTypeface(Typeface.MONOSPACE);
            box.setGravity(Gravity.CENTER);
            box.setPadding(0, ArisaUi.dp(context, 8), 0, ArisaUi.dp(context, 8));
            box.setMinHeight(ArisaUi.dp(context, 48));
            box.setBackground(outline(context));
            boolean last = i == boxes.length - 1;
            int action = last ? EditorInfo.IME_ACTION_DONE : EditorInfo.IME_ACTION_NEXT;
            int flags = EditorInfo.IME_FLAG_NO_EXTRACT_UI | EditorInfo.IME_FLAG_NO_FULLSCREEN;
            if (Build.VERSION.SDK_INT >= 26) {
                box.setImportantForAutofill(View.IMPORTANT_FOR_AUTOFILL_NO);
                flags |= EditorInfo.IME_FLAG_NO_PERSONALIZED_LEARNING;
            }
            box.setImeOptions(action | flags);
            if (last) box.setOnEditorActionListener((v, id, event) -> {
                if (id != EditorInfo.IME_ACTION_DONE) return false;
                submit.run();
                return true;
            });
            LayoutParams params = new LayoutParams(0, LayoutParams.WRAP_CONTENT, 1f);
            if (i != 0) params.leftMargin = ArisaUi.dp(context, 8);
            addView(box, params);
        }
    }

    private static StateListDrawable outline(Context context) {
        StateListDrawable background = new StateListDrawable();
        for (boolean active : new boolean[]{true, false}) {
            GradientDrawable shape = ArisaUi.shape(context, 0xff0e1622, 6);
            shape.setStroke(ArisaUi.dp(context, active ? 2 : 1), active ? ArisaUi.CYAN : 0xff67798e);
            background.addState(active ? new int[]{android.R.attr.state_focused} : new int[0], shape);
        }
        return background;
    }

    String value() {
        StringBuilder digits = new StringBuilder(16);
        for (EditText box : boxes) digits.append(box.getText());
        return digits.toString();
    }

    private void paste(String digits) {
        updating = true;
        for (int i = 0; i < boxes.length; i++) boxes[i].setText(digits.substring(i * 4, i * 4 + 4));
        updating = false;
        boxes[3].requestFocus();
        boxes[3].setSelection(4);
        changed.run();
    }

    private final class Box extends EditText implements TextWatcher {
        private final int index;

        Box(Context context, int index) {
            super(context);
            this.index = index;
            setFilters(new InputFilter[]{(source, start, end, dest, left, right) -> {
                if (end - start > 4) {
                    try {
                        String digits = BridgeCode.digits(source.subSequence(start, end).toString());
                        post(() -> paste(digits));
                    } catch (IllegalArgumentException ignored) { }
                    return dest.subSequence(left, right);
                }
                if (dest.length() - (right - left) + end - start > 4) return dest.subSequence(left, right);
                return null;
            }});
            addTextChangedListener(this);
            setOnKeyListener((v, key, event) -> key == KeyEvent.KEYCODE_DEL
                    && event.getAction() == KeyEvent.ACTION_DOWN && erasePrevious());
        }

        private boolean erasePrevious() {
            if (index == 0 || length() != 0) return false;
            EditText previous = boxes[index - 1];
            previous.requestFocus();
            int end = previous.length();
            if (end != 0) previous.getText().delete(end - 1, end);
            previous.setSelection(previous.length());
            return true;
        }

        @Override public InputConnection onCreateInputConnection(EditorInfo info) {
            InputConnection base = super.onCreateInputConnection(info);
            if (base == null) return null;
            return new InputConnectionWrapper(base, false) {
                @Override public boolean deleteSurroundingText(int before, int after) {
                    if (before == 1 && after == 0 && erasePrevious()) return true;
                    return super.deleteSurroundingText(before, after);
                }
            };
        }

        @Override public void beforeTextChanged(CharSequence s, int start, int count, int after) { }
        @Override public void onTextChanged(CharSequence s, int start, int before, int count) { }
        @Override public void afterTextChanged(Editable s) {
            if (updating) return;
            if (s.length() == 4 && index < 3 && hasFocus()) boxes[index + 1].requestFocus();
            changed.run();
        }
    }
}
