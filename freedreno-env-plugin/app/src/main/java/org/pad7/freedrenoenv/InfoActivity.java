package org.pad7.freedrenoenv;
import android.app.Activity;
import android.os.Bundle;
import android.widget.TextView;

public final class InfoActivity extends Activity {
    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        TextView text = new TextView(this);
        text.setTextSize(17);
        text.setPadding(28, 38, 28, 24);
        text.setText(
            "Freedreno environment fix for Zalith Launcher 2 (Android).\n\n"
            + "Install this APK, restart Zalith, and select 'Freedreno (Pad7 env fix)' under Renderer.\n\n"
            + "Sets LIB_MESA_NAME=libOSMesa_8.so before native OpenGL initialization.\n\n"
            + "This plugin does not contain a GPU driver. It uses Zalith's bundled libOSMesa_8.so.\n\n"
            + "Use for Minecraft 1.21.11 and older compatible releases, up to 26.2. "
            + "Minecraft 26.3 requires different rendering compatibility.\n\n"
            + "If graphics still crash, use MobileGlues. "
            + "Uninstall this APK to remove the renderer plugin."
        );
        setContentView(text);
    }
}
