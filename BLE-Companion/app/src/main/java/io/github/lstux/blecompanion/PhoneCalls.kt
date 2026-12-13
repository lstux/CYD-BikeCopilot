package io.github.lstux.blecompanion

import android.Manifest
import android.annotation.SuppressLint
import android.content.Context
import android.content.pm.PackageManager
import android.net.Uri
import android.os.Build
import android.telecom.TelecomManager
import android.telephony.PhoneStateListener
import android.telephony.TelephonyCallback
import android.telephony.TelephonyManager
import androidx.core.content.ContextCompat
import io.github.lstux.blecompanion.proto.BikeProto
import java.util.concurrent.Executor

/**
 * Appels du téléphone, pour les cartes :
 *  - suit l'état (rien / sonnerie / en ligne) et le signale via [onState] ;
 *  - décroche, refuse ou raccroche, et appelle un favori, sur demande de la carte (CALL_ACTION).
 *
 * Le son reste sur le téléphone ou le casque Bluetooth : la carte n'est qu'une télécommande.
 * Permissions (écran « Téléphone ») : READ_PHONE_STATE (état), ANSWER_PHONE_CALLS (décrocher, raccrocher),
 * CALL_PHONE (appeler un favori).
 */
class PhoneCalls(private val ctx: Context, private val onState: (Int) -> Unit) {
    var state = BikeProto.CALL_IDLE
        private set

    private val tm = ctx.getSystemService(TelephonyManager::class.java)
    private val telecom = ctx.getSystemService(TelecomManager::class.java)
    private var callback: Any? = null // TelephonyCallback (Android 12+) ou PhoneStateListener

    private fun has(p: String) = ContextCompat.checkSelfPermission(ctx, p) == PackageManager.PERMISSION_GRANTED

    private fun fromTelephony(s: Int) = when (s) {
        TelephonyManager.CALL_STATE_RINGING -> BikeProto.CALL_RINGING
        TelephonyManager.CALL_STATE_OFFHOOK -> BikeProto.CALL_ACTIVE // en ligne, ou appel sortant en cours
        else -> BikeProto.CALL_IDLE
    }

    private fun changed(s: Int) {
        val v = fromTelephony(s)
        if (v == state) return
        state = v
        if (v == BikeProto.CALL_IDLE) Bridge.callerName = ""
        onState(v)
    }

    /** false si la permission READ_PHONE_STATE manque (Android 12+ l'exige pour suivre l'état). */
    @SuppressLint("MissingPermission")
    fun start(): Boolean {
        if (tm == null || callback != null) return callback != null
        if (Build.VERSION.SDK_INT >= 31) {
            if (!has(Manifest.permission.READ_PHONE_STATE)) return false
            val cb = object : TelephonyCallback(), TelephonyCallback.CallStateListener {
                override fun onCallStateChanged(s: Int) = changed(s)
            }
            tm.registerTelephonyCallback(ContextCompat.getMainExecutor(ctx) as Executor, cb)
            callback = cb
        } else {
            @Suppress("DEPRECATION")
            val l = object : PhoneStateListener() {
                @Deprecated("remplacé par TelephonyCallback à partir d'Android 12")
                override fun onCallStateChanged(s: Int, number: String?) = changed(s)
            }
            @Suppress("DEPRECATION")
            tm.listen(l, PhoneStateListener.LISTEN_CALL_STATE)
            callback = l
        }
        return true
    }

    fun stop() {
        val cb = callback ?: return
        if (Build.VERSION.SDK_INT >= 31 && cb is TelephonyCallback) tm?.unregisterTelephonyCallback(cb)
        else @Suppress("DEPRECATION") tm?.listen(cb as PhoneStateListener, PhoneStateListener.LISTEN_NONE)
        callback = null
    }

    /** Action demandée depuis la carte ; renvoie un court texte d'état pour l'appli. */
    @SuppressLint("MissingPermission")
    fun act(action: Int, index: Int): String {
        try {
            when (action) {
                BikeProto.ACT_ANSWER -> {
                    if (!has(Manifest.permission.ANSWER_PHONE_CALLS)) return "décrocher : permission « appels » manquante"
                    @Suppress("DEPRECATION")
                    telecom?.acceptRingingCall()
                    return "appel décroché depuis la carte"
                }
                BikeProto.ACT_REJECT -> {
                    if (!has(Manifest.permission.ANSWER_PHONE_CALLS)) return "raccrocher : permission « appels » manquante"
                    if (Build.VERSION.SDK_INT < 28) return "raccrocher depuis la carte : Android 9 minimum"
                    @Suppress("DEPRECATION")
                    telecom?.endCall()
                    return "appel terminé depuis la carte"
                }
                BikeProto.ACT_DIAL -> {
                    val c = Store.contacts(ctx).getOrNull(index) ?: return "favori n°${index + 1} inconnu"
                    if (!has(Manifest.permission.CALL_PHONE)) return "appeler : permission « appels » manquante"
                    if (state != BikeProto.CALL_IDLE) return "appel déjà en cours"
                    telecom?.placeCall(Uri.fromParts("tel", c.number, null), null)
                    Bridge.callerName = c.name
                    return "appel de ${c.name} depuis la carte"
                }
            }
        } catch (e: Exception) {
            return "action d'appel impossible : ${e.message}"
        }
        return "action d'appel inconnue ($action)"
    }

    companion object {
        /** Permissions « Téléphone » à demander (selon la version d'Android). */
        fun permissions(): Array<String> = buildList {
            add(Manifest.permission.READ_PHONE_STATE)
            add(Manifest.permission.ANSWER_PHONE_CALLS)
            add(Manifest.permission.CALL_PHONE)
        }.toTypedArray()
    }
}
