package io.github.lstux.blecompanion

import android.content.Context
import android.content.Intent
import android.graphics.Typeface
import android.net.wifi.WifiManager
import android.os.Bundle
import android.text.InputType
import android.widget.Button
import android.widget.CheckBox
import android.widget.EditText
import android.widget.LinearLayout
import android.widget.TextView
import androidx.appcompat.app.AppCompatActivity
import androidx.core.view.ViewCompat
import androidx.core.view.WindowInsetsCompat
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.lifecycleScope
import androidx.lifecycle.repeatOnLifecycle
import kotlinx.coroutines.launch

/**
 * « Wi-Fi du compteur » : envoie aux cartes connectées (ONX2432G028) le réseau Wi-Fi qu'elles utiliseront pour
 * leurs mises à jour et le mode Transfert. Le nom du réseau est pré-rempli avec celui du téléphone.
 * La carte n'accepte le réseau que sur une liaison chiffrée (téléphone appairé, code affiché par la carte).
 */
class WifiActivity : AppCompatActivity() {
    private lateinit var status: TextView

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val d = resources.displayMetrics.density
        val root = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        root.addView(TextView(this).apply {
            text = "Wi-Fi du compteur"
            textSize = 24f
            setTypeface(typeface, Typeface.BOLD)
        })
        root.addView(TextView(this).apply {
            text = "Réseau utilisé par la carte pour ses mises à jour et le transfert de fichiers. " +
                "Le téléphone doit être appairé avec la carte (code affiché sur la carte) : le mot de passe passe chiffré."
            alpha = 0.8f
            setPadding(0, (8 * d).toInt(), 0, (12 * d).toInt())
        })
        val ssid = EditText(this).apply {
            hint = "Nom du réseau"
            setSingleLine()
            setText(currentSsid())
        }
        val pass = EditText(this).apply {
            hint = "Mot de passe"
            setSingleLine()
            inputType = InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_VARIATION_PASSWORD
        }
        val show = CheckBox(this).apply {
            text = "Afficher le mot de passe"
            setOnCheckedChangeListener { _, on ->
                pass.inputType = InputType.TYPE_CLASS_TEXT or
                    if (on) InputType.TYPE_TEXT_VARIATION_VISIBLE_PASSWORD else InputType.TYPE_TEXT_VARIATION_PASSWORD
                pass.setSelection(pass.text.length)
            }
        }
        status = TextView(this).apply { setPadding(0, (12 * d).toInt(), 0, 0) }
        val send = Button(this).apply {
            text = "Envoyer aux cartes connectées"
            isAllCaps = false
            setOnClickListener {
                val s = ssid.text.toString().trim()
                val p = pass.text.toString()
                when {
                    !Bridge.state.value.running -> say("Démarre d'abord le pont (écran principal).")
                    io.github.lstux.blecompanion.proto.BikeProto.encodeWifi(s, p) == null ->
                        say("Nom (1 à 32 caractères) ou mot de passe (64 au plus) invalide.")
                    else -> Bridge.commands.tryEmit(Command.SetWifi(s, p))
                }
            }
        }
        listOf(ssid, pass, show, send, status).forEach { root.addView(it) }
        root.addView(Button(this).apply {
            text = "Retour"
            isAllCaps = false
            setOnClickListener { finish() }
        })
        setContentView(root)
        val margin = (16 * d).toInt()
        ViewCompat.setOnApplyWindowInsetsListener(root) { v, insets ->
            val bars = insets.getInsets(WindowInsetsCompat.Type.systemBars() or WindowInsetsCompat.Type.displayCutout())
            v.setPadding(bars.left + margin, bars.top + margin, bars.right + margin, bars.bottom + margin)
            insets
        }
        // L'état de chaque carte (dont « réseau Wi-Fi enregistré ») s'affiche sous le bouton
        lifecycleScope.launch {
            repeatOnLifecycle(Lifecycle.State.STARTED) {
                Bridge.state.collect { s ->
                    status.text = when {
                        !s.running -> "Pont arrêté."
                        s.devices.isEmpty() -> "Aucune carte connectée."
                        else -> (if (s.message.isNotEmpty()) s.message + "\n\n" else "") +
                            s.devices.joinToString("\n") { "${it.name} : ${it.detail.substringAfterLast("\n").trim()}" }
                    }
                }
            }
        }
    }

    private fun say(t: String) {
        Bridge.state.value = Bridge.state.value.copy(message = t)
    }

    /** Réseau Wi-Fi du téléphone (vide si inconnu : Android le cache sans la permission de position). */
    @Suppress("DEPRECATION")
    private fun currentSsid(): String {
        val wm = applicationContext.getSystemService(Context.WIFI_SERVICE) as? WifiManager ?: return ""
        val s = try { wm.connectionInfo?.ssid } catch (_: Exception) { null } ?: return ""
        return s.removePrefix("\"").removeSuffix("\"").takeIf { it != "<unknown ssid>" } ?: ""
    }

    companion object {
        fun open(from: AppCompatActivity) = from.startActivity(Intent(from, WifiActivity::class.java))
    }
}
