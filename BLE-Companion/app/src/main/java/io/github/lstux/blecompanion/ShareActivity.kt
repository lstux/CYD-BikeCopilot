package io.github.lstux.blecompanion

import android.content.Intent
import android.graphics.Typeface
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.widget.Button
import android.widget.LinearLayout
import android.widget.TextView
import androidx.appcompat.app.AppCompatActivity
import androidx.core.content.ContextCompat
import androidx.core.view.ViewCompat
import androidx.core.view.WindowInsetsCompat
import androidx.lifecycle.lifecycleScope
import io.github.lstux.blecompanion.proto.GeoParse
import kotlinx.coroutines.launch
import java.util.Locale

/**
 * Reçoit ce qu'on partage vers BLE-Companion depuis une autre appli :
 *  - un lieu (Google Maps, OsmAnd, Organic Maps, un lien, une adresse `geo:`…) -> « Y aller » ou « Ajouter aux lieux » ;
 *  - un fichier GPX -> importé, puis « Envoyer aux cartes ».
 * Le pont (BridgeService) est démarré s'il ne tourne pas et que les permissions sont déjà accordées.
 */
class ShareActivity : AppCompatActivity() {
    private lateinit var body: LinearLayout
    private lateinit var info: TextView

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val d = resources.displayMetrics.density
        body = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        val title = TextView(this).apply {
            text = "BLE-Companion"
            textSize = 22f
            setTypeface(typeface, Typeface.BOLD)
        }
        info = TextView(this).apply {
            textSize = 16f
            setPadding(0, (12 * d).toInt(), 0, (12 * d).toInt())
        }
        body.addView(title)
        body.addView(info)
        setContentView(body)
        val margin = (20 * d).toInt()
        ViewCompat.setOnApplyWindowInsetsListener(body) { v, insets ->
            val bars = insets.getInsets(WindowInsetsCompat.Type.systemBars() or WindowInsetsCompat.Type.displayCutout())
            v.setPadding(bars.left + margin, bars.top + margin, bars.right + margin, bars.bottom + margin)
            insets
        }
        handle(intent)
    }

    private fun button(label: String, onClick: () -> Unit) {
        body.addView(Button(this).apply {
            text = label
            isAllCaps = false
            setOnClickListener { onClick() }
        })
    }

    private fun ensureBridge() {
        if (!Bridge.state.value.running && Permissions.hasEssential(this)) {
            ContextCompat.startForegroundService(this, Intent(this, BridgeService::class.java))
        }
    }

    private fun handle(i: Intent) {
        val stream: Uri? = if (Build.VERSION.SDK_INT >= 33) {
            i.getParcelableExtra(Intent.EXTRA_STREAM, Uri::class.java)
        } else {
            @Suppress("DEPRECATION")
            i.getParcelableExtra(Intent.EXTRA_STREAM)
        }
        val data = i.data
        when {
            // Fichier GPX (partagé, ou ouvert depuis un gestionnaire de fichiers)
            stream != null -> gpx(stream)
            data != null && data.scheme != "geo" && data.scheme != "http" && data.scheme != "https" -> gpx(data)
            // Lieu : adresse geo:, lien, ou texte
            else -> place(data?.toString() ?: listOfNotNull(i.getStringExtra(Intent.EXTRA_SUBJECT), i.getStringExtra(Intent.EXTRA_TEXT)).joinToString("\n"))
        }
    }

    private fun gpx(uri: Uri) {
        val r = Store.importGpx(this, uri)
        if (r.startsWith("!")) {
            info.text = "Import impossible : ${r.substring(1)}"
            button("Fermer") { finish() }
            return
        }
        info.text = "Trace « $r » importée.\nL'envoyer maintenant aux cartes connectées ? Elle sera suivie tout de suite."
        button("Envoyer aux cartes") {
            if (Bridge.state.value.running) Bridge.commands.tryEmit(Command.SendRoute(r))
            else Bridge.pendingRoute = r // envoyée quand le pont aura connecté une carte
            ensureBridge()
            PlacesActivity.open(this)
            finish()
        }
        button("Garder pour plus tard") { finish() }
    }

    private fun place(text: String) {
        if (text.isBlank()) {
            info.text = "Rien à recevoir dans ce partage."
            button("Fermer") { finish() }
            return
        }
        info.text = "Recherche de la position…"
        lifecycleScope.launch {
            val r = PlaceResolver.resolve(this@ShareActivity, text)
            val p = r.place
            if (p == null) {
                info.text = "Lieu non reconnu : ${r.error}.\n\n$text"
                button("Fermer") { finish() }
                return@launch
            }
            info.text = String.format(Locale.US, "%s\n%.5f, %.5f", p.name, p.lat, p.lon)
            button("Y aller maintenant") {
                ensureBridge()
                Bridge.commands.tryEmit(Command.GoTo(p))
                Bridge.lastGoTo = p to android.os.SystemClock.elapsedRealtime()
                finish()
            }
            button("Ajouter aux lieux") { add(p, go = false) }
            button("Ajouter et y aller") { add(p, go = true) }
            button("Annuler") { finish() }
        }
    }

    private fun add(p: GeoParse.Place, go: Boolean) {
        if (!Store.addPlace(this, p)) {
            info.text = "${info.text}\n\nListe pleine (${Store.MAX_PLACES} lieux) : supprimes-en un dans « Lieux et traces »."
            return
        }
        ensureBridge()
        Bridge.commands.tryEmit(Command.SyncPlaces)
        if (go) {
            Bridge.commands.tryEmit(Command.GoTo(p))
            Bridge.lastGoTo = p to android.os.SystemClock.elapsedRealtime()
        }
        finish()
    }
}
