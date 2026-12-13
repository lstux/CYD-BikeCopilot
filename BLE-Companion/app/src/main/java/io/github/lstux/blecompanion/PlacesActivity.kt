package io.github.lstux.blecompanion

import android.content.Intent
import android.graphics.Typeface
import android.os.Bundle
import android.view.Gravity
import android.view.View
import android.view.ViewGroup
import android.widget.Button
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import androidx.activity.result.contract.ActivityResultContracts
import androidx.appcompat.app.AppCompatActivity
import androidx.core.view.ViewCompat
import androidx.core.view.WindowInsetsCompat
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.lifecycleScope
import androidx.lifecycle.repeatOnLifecycle
import kotlinx.coroutines.launch
import java.util.Locale

/**
 * Écran « Lieux et traces » : la liste des lieux envoyés aux cartes (Y aller, monter, supprimer) et des traces GPX
 * importées (Envoyer, supprimer). On ajoute un lieu en le partageant depuis une appli de cartes vers BLE-Companion,
 * une trace avec « Importer un GPX » ou en partageant le fichier.
 * L'écran est construit dans le code (pas de XML) : il est fait de lignes simples, recréées à chaque changement.
 */
class PlacesActivity : AppCompatActivity() {
    private lateinit var list: LinearLayout
    private lateinit var status: TextView

    private val pickGpx = registerForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
        if (uri == null) return@registerForActivityResult
        val r = Store.importGpx(this, uri)
        if (r.startsWith("!")) say(r.substring(1)) else {
            say("Trace « $r » importée")
            render()
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val d = resources.displayMetrics.density
        val root = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        val title = TextView(this).apply {
            text = "Lieux et traces"
            textSize = 24f
            setTypeface(typeface, Typeface.BOLD)
        }
        status = TextView(this).apply {
            textSize = 14f
            alpha = 0.8f
            setPadding(0, (6 * d).toInt(), 0, (6 * d).toInt())
        }
        list = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        val scroll = ScrollView(this).apply { addView(list) }
        root.addView(title)
        root.addView(status)
        root.addView(scroll, LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f))
        setContentView(root)

        val margin = (16 * d).toInt()
        ViewCompat.setOnApplyWindowInsetsListener(root) { v, insets ->
            val bars = insets.getInsets(WindowInsetsCompat.Type.systemBars() or WindowInsetsCompat.Type.displayCutout())
            v.setPadding(bars.left + margin, bars.top + margin, bars.right + margin, bars.bottom + margin)
            insets
        }
        lifecycleScope.launch {
            repeatOnLifecycle(Lifecycle.State.STARTED) { Bridge.state.collect { renderStatus(it) } }
        }
        render()
    }

    override fun onResume() {
        super.onResume()
        render() // un lieu a pu être ajouté par un partage entre-temps
    }

    private fun renderStatus(s: UiState) {
        status.text = when {
            !s.running -> "Pont arrêté : démarre-le sur l'écran principal pour envoyer aux cartes."
            s.readyCount == 0 -> "Aucune carte connectée : lieux et destination seront envoyés à la connexion."
            else -> "${s.readyCount} carte(s) connectée(s)." + if (s.message.isNotEmpty()) "\n${s.message}" else ""
        }
    }

    private fun say(t: String) {
        Bridge.state.value = Bridge.state.value.copy(message = t)
    }

    private fun section(text: String) = TextView(this).apply {
        this.text = text
        textSize = 12f
        alpha = 0.7f
        setTypeface(typeface, Typeface.BOLD)
        setPadding(0, (18 * resources.displayMetrics.density).toInt(), 0, (6 * resources.displayMetrics.density).toInt())
    }

    private fun small(label: String, onClick: () -> Unit) = Button(this).apply {
        text = label
        isAllCaps = false
        minWidth = 0
        minimumWidth = 0
        setOnClickListener { onClick() }
    }

    /** Une ligne : texte (titre + détail) à gauche, boutons à droite. */
    private fun row(titleText: String, detailText: String, vararg buttons: Button): View {
        val d = resources.displayMetrics.density
        val r = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setBackgroundResource(R.drawable.card)
            setPadding((12 * d).toInt(), (6 * d).toInt(), (6 * d).toInt(), (6 * d).toInt())
        }
        val texts = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        texts.addView(TextView(this).apply { text = titleText; textSize = 16f })
        if (detailText.isNotEmpty()) texts.addView(TextView(this).apply { text = detailText; textSize = 12f; alpha = 0.7f })
        r.addView(texts, LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f))
        buttons.forEach { r.addView(it) }
        val lp = LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT)
        lp.topMargin = (6 * d).toInt()
        r.layoutParams = lp
        return r
    }

    private fun render() {
        list.removeAllViews()
        // --- lieux ---
        val places = Store.places(this)
        list.addView(section("LIEUX (${places.size}/${Store.MAX_PLACES}) — proposés dans la liste « Destination » des cartes"))
        if (places.isEmpty()) {
            list.addView(TextView(this).apply {
                text = "Aucun lieu. Pour en ajouter : dans Google Maps (ou une autre appli de cartes), « Partager » un lieu " +
                    "puis choisir BLE-Companion."
                alpha = 0.8f
            })
        }
        places.forEachIndexed { i, p ->
            list.addView(
                row(
                    p.name, String.format(Locale.US, "%.5f, %.5f", p.lat, p.lon),
                    small("Y aller") {
                        Bridge.commands.tryEmit(Command.GoTo(p))
                        say("Destination « ${p.name} » envoyée")
                    },
                    small("▲") {
                        if (i > 0) {
                            Store.movePlace(this, p.name, -1)
                            Bridge.commands.tryEmit(Command.SyncPlaces)
                            render()
                        }
                    },
                    small("✕") {
                        Store.removePlace(this, p.name)
                        Bridge.commands.tryEmit(Command.SyncPlaces)
                        render()
                    },
                ),
            )
        }
        // --- traces ---
        val routes = Store.routes(this)
        list.addView(section("TRACES GPX — envoyées sur la carte SD (dossier /routes/)"))
        list.addView(Button(this).apply {
            text = "Importer un GPX…"
            isAllCaps = false
            setOnClickListener { pickGpx.launch(arrayOf("application/gpx+xml", "application/octet-stream", "text/xml", "*/*")) }
        })
        routes.forEach { f ->
            val name = f.name.removeSuffix(".gpx")
            val km = try { Store.routeKm(f) } catch (_: Exception) { 0.0 }
            list.addView(
                row(
                    name, String.format(Locale.FRANCE, "%.1f km · %d Ko", km, (f.length() + 1023) / 1024),
                    small("Envoyer") {
                        Bridge.commands.tryEmit(Command.SendRoute(name))
                        say("Envoi de « $name »…")
                    },
                    small("✕") {
                        Store.removeRoute(this, name)
                        render()
                    },
                ),
            )
        }
        list.addView(section(""))
        list.addView(Button(this).apply {
            text = "Retour"
            isAllCaps = false
            setOnClickListener { finish() }
        })
    }

    companion object {
        fun open(from: AppCompatActivity) = from.startActivity(Intent(from, PlacesActivity::class.java))
    }
}
