package io.github.lstux.blecompanion

import io.github.lstux.blecompanion.proto.GeoParse
import kotlinx.coroutines.flow.MutableSharedFlow
import kotlinx.coroutines.flow.MutableStateFlow

/** État d'une liaison avec une carte. */
enum class LinkState { CONNECTING, DISCOVERING, READY, DISCONNECTED, INCOMPATIBLE }

/** Ce que l'écran affiche pour une carte. */
data class DeviceUi(val address: String, val name: String, val state: LinkState, val detail: String)

/** Tout ce que l'écran a besoin de savoir. Immuable : le service en publie un nouveau à chaque changement. */
data class UiState(
    val running: Boolean = false,
    val message: String = "",
    val gps: String = "",
    val devices: List<DeviceUi> = emptyList(),
) {
    val readyCount: Int get() = devices.count { it.state == LinkState.READY }
}

/** Ordres donnés par les écrans au service (qui seul parle aux cartes). */
sealed class Command {
    /** Aller à ce lieu (DEST), sur toutes les cartes connectées. */
    data class GoTo(val place: GeoParse.Place) : Command()

    /** Renvoyer la liste des lieux (PLACE) après un ajout ou une suppression. */
    data object SyncPlaces : Command()

    /** Envoyer une trace GPX importée (FILE_*) aux cartes connectées. */
    data class SendRoute(val name: String) : Command()

    /** Donner un réseau Wi-Fi aux cartes connectées qui en ont besoin (mises à jour, transfert de fichiers). */
    data class SetWifi(val ssid: String, val password: String) : Command()

    /** Notification du téléphone à afficher sur les cartes (NotifListener). */
    data class Notify(val id: Int, val kind: Int, val app: String, val title: String, val text: String) : Command()

    /** Nom de l'interlocuteur trouvé dans la notification d'appel (renvoyé avec l'état en cours). */
    data class CallerName(val name: String) : Command()

    /** Renvoyer la liste des contacts favoris (CONTACT) après un changement. */
    data object SyncContacts : Command()

    /** Guidage (Google Maps) : prochain virage ; bits = flèche 32 x 32 (null : pas d'icône). */
    data class Nav(val iconId: Int, val bits: ByteArray?, val dist: String, val instr: String, val info: String) : Command()

    /** Fin du guidage. */
    data object NavStop : Command()
}

/**
 * Point de rencontre entre le service (qui travaille en arrière-plan) et l'écran (qui affiche).
 * Un StateFlow est une « variable observable » : l'écran s'abonne et est prévenu à chaque nouvelle valeur.
 * C'est la solution la plus simple pour une appli à un seul processus ; on pourra passer à un service « lié » plus tard.
 */
object Bridge {
    val state = MutableStateFlow(UiState())

    /** Ordres des écrans ; lus par BridgeService tant qu'il tourne. */
    val commands = MutableSharedFlow<Command>(extraBufferCapacity = 16)

    /**
     * Dernière destination demandée, et quand (elapsedRealtime). Envoyée aussi aux cartes qui se connectent
     * peu après (3 min) : on peut partager un lieu avant que la carte soit allumée.
     */
    @Volatile var lastGoTo: Pair<GeoParse.Place, Long>? = null

    /** Trace à envoyer à la prochaine carte qui se connecte (demandée alors qu'aucune n'était prête). */
    @Volatile var pendingRoute: String? = null

    /** Nom de l'interlocuteur de l'appel en cours (notification du téléphone), vide si inconnu. */
    @Volatile var callerName: String = ""

    /** Guidage en cours (pour les cartes qui se connectent pendant le trajet), null sinon. */
    @Volatile var nav: Command.Nav? = null
}
