package io.github.lstux.blecompanion

import android.Manifest
import android.app.Activity
import android.content.Intent
import android.content.pm.PackageManager
import android.graphics.Typeface
import android.os.Bundle
import android.provider.ContactsContract
import android.provider.Settings
import android.view.Gravity
import android.view.View
import android.view.ViewGroup
import android.widget.Button
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.Switch
import android.widget.TextView
import androidx.activity.result.contract.ActivityResultContracts
import androidx.appcompat.app.AppCompatActivity
import androidx.core.app.NotificationManagerCompat
import androidx.core.content.ContextCompat
import androidx.core.view.ViewCompat
import androidx.core.view.WindowInsetsCompat

/**
 * Écran « Téléphone » : ce que les cartes reçoivent du téléphone.
 *  - notifications : accès aux notifications (réglage Android), messages seulement ou toutes les applis ;
 *  - appels : permissions pour suivre l'appel, décrocher/raccrocher et appeler depuis la carte ;
 *  - favoris : jusqu'à 8 contacts, appelables depuis la liste « Téléphone » de la carte.
 * Construit dans le code, comme « Lieux et traces ».
 */
class PhoneActivity : AppCompatActivity() {
    private lateinit var list: LinearLayout

    private val askPerms = registerForActivityResult(ActivityResultContracts.RequestMultiplePermissions()) {
        Bridge.commands.tryEmit(Command.SyncContacts) // relance le suivi des appels si le pont tourne
        render()
    }

    // Choisir un numéro dans les contacts : l'appli reçoit le droit de lire CE numéro, sans permission « contacts ».
    private val pickContact = registerForActivityResult(ActivityResultContracts.StartActivityForResult()) { r ->
        val uri = r.data?.data
        if (r.resultCode != Activity.RESULT_OK || uri == null) return@registerForActivityResult
        val proj = arrayOf(ContactsContract.CommonDataKinds.Phone.DISPLAY_NAME, ContactsContract.CommonDataKinds.Phone.NUMBER)
        try {
            contentResolver.query(uri, proj, null, null, null)?.use { c ->
                if (c.moveToFirst()) {
                    val name = c.getString(0) ?: ""
                    val number = (c.getString(1) ?: "").replace(Regex("[^+0-9*#]"), "")
                    if (number.isNotEmpty()) {
                        if (!Store.addContact(this, Store.Contact(name.ifEmpty { number }, number))) say("8 favoris au plus")
                        Bridge.commands.tryEmit(Command.SyncContacts)
                    }
                }
            }
        } catch (e: Exception) {
            say("Contact illisible : ${e.message}")
        }
        render()
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val d = resources.displayMetrics.density
        val root = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        root.addView(TextView(this).apply {
            text = "Téléphone"
            textSize = 24f
            setTypeface(typeface, Typeface.BOLD)
        })
        list = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        root.addView(ScrollView(this).apply { addView(list) }, LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f))
        setContentView(root)
        val margin = (16 * d).toInt()
        ViewCompat.setOnApplyWindowInsetsListener(root) { v, insets ->
            val bars = insets.getInsets(WindowInsetsCompat.Type.systemBars() or WindowInsetsCompat.Type.displayCutout())
            v.setPadding(bars.left + margin, bars.top + margin, bars.right + margin, bars.bottom + margin)
            insets
        }
    }

    override fun onResume() {
        super.onResume()
        render() // retour du réglage « accès aux notifications »
        Bridge.commands.tryEmit(Command.SyncContacts) // le pont réessaie appels et musique si l'accès vient d'être donné
    }

    private fun say(t: String) {
        Bridge.state.value = Bridge.state.value.copy(message = t)
        android.widget.Toast.makeText(this, t, android.widget.Toast.LENGTH_SHORT).show()
    }

    private fun dp(v: Int) = (v * resources.displayMetrics.density).toInt()

    private fun section(text: String) = TextView(this).apply {
        this.text = text
        textSize = 12f
        alpha = 0.7f
        setTypeface(typeface, Typeface.BOLD)
        setPadding(0, dp(18), 0, dp(6))
    }

    private fun note(text: String) = TextView(this).apply {
        this.text = text
        textSize = 13f
        alpha = 0.8f
        setPadding(0, dp(2), 0, dp(4))
    }

    private fun button(label: String, onClick: () -> Unit) = Button(this).apply {
        text = label
        isAllCaps = false
        minWidth = 0
        minimumWidth = 0
        setOnClickListener { onClick() }
    }

    private fun row(titleText: String, detailText: String, vararg buttons: View): View {
        val r = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setBackgroundResource(R.drawable.card)
            setPadding(dp(12), dp(6), dp(6), dp(6))
        }
        val texts = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        texts.addView(TextView(this).apply { text = titleText; textSize = 16f })
        if (detailText.isNotEmpty()) texts.addView(TextView(this).apply { text = detailText; textSize = 12f; alpha = 0.7f })
        r.addView(texts, LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f))
        buttons.forEach { r.addView(it) }
        val lp = LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT)
        lp.topMargin = dp(6)
        r.layoutParams = lp
        return r
    }

    private fun switch(on: Boolean, onChange: (Boolean) -> Unit) = Switch(this).apply {
        isChecked = on
        setOnCheckedChangeListener { _, v -> onChange(v) }
    }

    private fun granted(p: String) = ContextCompat.checkSelfPermission(this, p) == PackageManager.PERMISSION_GRANTED

    private fun render() {
        list.removeAllViews()

        // --- notifications ---
        list.addView(section("NOTIFICATIONS"))
        val access = NotificationManagerCompat.getEnabledListenerPackages(this).contains(packageName)
        list.addView(
            row(
                "Accès aux notifications", if (access) "autorisé" else "à autoriser dans les réglages Android",
                button(if (access) "Réglage" else "Autoriser") {
                    startActivity(Intent(Settings.ACTION_NOTIFICATION_LISTENER_SETTINGS))
                },
            ),
        )
        list.addView(row("Envoyer aux cartes", "bandeau en haut de l'écran du compteur", switch(Store.notifEnabled(this)) {
            Store.setNotifEnabled(this, it)
        }))
        list.addView(row("Toutes les applis", "sinon : messages et appels manqués seulement", switch(Store.notifAll(this)) {
            Store.setNotifAll(this, it)
        }))

        list.addView(note("Musique : avec cet accès, la carte affiche le morceau en cours et pilote le lecteur " +
            "(lecture/pause, suivant, précédent)."))

        // --- guidage ---
        list.addView(section("GUIDAGE"))
        list.addView(row("Guidage Google Maps", "flèche et distance du prochain virage sur la carte", switch(Store.navEnabled(this)) {
            Store.setNavEnabled(this, it)
        }))
        list.addView(note("Utilise aussi l'accès aux notifications. Si rien n'arrive pendant un guidage : désactiver les " +
            "« Live Updates » de Maps (Réglages Android → Applis → Maps → Notifications)."))

        // --- météo ---
        list.addView(section("MÉTÉO"))
        list.addView(row("Météo et vent", "ici (toutes les 15 min) et à destination, par Open-Meteo", switch(Store.weatherEnabled(this)) {
            Store.setWeatherEnabled(this, it)
        }))

        // --- appels ---
        list.addView(section("APPELS"))
        val perms = PhoneCalls.permissions()
        val missing = perms.filter { !granted(it) }
        list.addView(
            row(
                "Appels depuis la carte",
                if (missing.isEmpty()) "décrocher, refuser, raccrocher, appeler un favori" else "permissions à accorder",
                *(if (missing.isEmpty()) emptyArray() else arrayOf(button("Autoriser") { askPerms.launch(perms) })),
            ),
        )
        list.addView(note("Le son reste sur le téléphone ou le casque : la carte sert de télécommande."))
        if (!granted(Manifest.permission.READ_PHONE_STATE)) {
            list.addView(note("Sans « Téléphone », la carte ne voit pas les appels entrants."))
        }

        // --- favoris ---
        val contacts = Store.contacts(this)
        list.addView(section("FAVORIS (${contacts.size}/${Store.MAX_CONTACTS}) — liste « Téléphone » de la carte"))
        contacts.forEachIndexed { i, c ->
            list.addView(
                row(
                    c.name, c.number,
                    button("▲") {
                        if (i > 0) {
                            Store.moveContact(this, c.number, -1)
                            Bridge.commands.tryEmit(Command.SyncContacts)
                            render()
                        }
                    },
                    button("✕") {
                        Store.removeContact(this, c.number)
                        Bridge.commands.tryEmit(Command.SyncContacts)
                        render()
                    },
                ),
            )
        }
        if (contacts.size < Store.MAX_CONTACTS) {
            list.addView(button("Ajouter un contact") {
                pickContact.launch(Intent(Intent.ACTION_PICK, ContactsContract.CommonDataKinds.Phone.CONTENT_URI))
            })
        }
    }

    companion object {
        fun open(from: AppCompatActivity) = from.startActivity(Intent(from, PhoneActivity::class.java))
    }
}
