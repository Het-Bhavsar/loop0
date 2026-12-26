package open.loop0

import android.view.WindowManager
import io.flutter.embedding.android.FlutterActivity
import io.flutter.embedding.engine.FlutterEngine
import io.flutter.plugin.common.MethodChannel

class MainActivity : FlutterActivity() {
    override fun configureFlutterEngine(flutterEngine: FlutterEngine) {
        super.configureFlutterEngine(flutterEngine)
        // lib/model/phone.dart: the screen stays on while a reading, a long download or an update runs
        MethodChannel(flutterEngine.dartExecutor.binaryMessenger, "open.loop0/phone").setMethodCallHandler { call, result ->
            if (call.method == "screenOn") {
                val flag = WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON
                if (call.arguments == true) window.addFlags(flag) else window.clearFlags(flag)
                result.success(null)
            } else {
                result.notImplemented()
            }
        }
    }
}
