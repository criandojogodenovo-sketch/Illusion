package vv.goni.editor

// ILLUSION 1.0.0 (STAGE 1) — O HOST DO OVERLAY COMPOSE NA VvActivity.
//
// A VvActivity é uma NativeActivity (o ciclo de vida do platform/main.cpp
// é intocável) — o overlay Compose vive numa JANELA PRÓPRIA (Dialog
// translúcido) composta POR CIMA do surface nativo: o viewport 3D da
// engine segue renderizando no fundo (o compositor junta as duas
// superfícies — ZERO conflito EGL/hwui), e os painéis Compose ocupam as
// faixas de sempre (toolbar/hierarquia/inspector/baixo).
//
// Os OWNERS do View tree (lifecycle/savedstate/viewmodel) são
// implementados NA ACTIVITY (uma NativeActivity é uma Activity — o
// ComponentActivity faz isto internamente; aqui são ~60 linhas do mesmo
// padrão) e instalados no decor do diálogo — o ComposeView exige-os.

import android.app.Activity
import android.app.Dialog
import android.graphics.Color
import android.graphics.drawable.ColorDrawable
import android.os.Bundle
import android.view.ViewGroup
import android.view.WindowManager
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.ComposeView
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.LifecycleOwner
import androidx.lifecycle.LifecycleRegistry
import androidx.lifecycle.setViewTreeLifecycleOwner
import androidx.lifecycle.ViewModelStore
import androidx.lifecycle.ViewModelStoreOwner
import androidx.lifecycle.setViewTreeViewModelStoreOwner
import androidx.savedstate.SavedStateRegistry
import androidx.savedstate.SavedStateRegistryController
import androidx.savedstate.SavedStateRegistryOwner
import androidx.savedstate.setViewTreeSavedStateRegistryOwner

/** Os owners que o Compose exige (o padrão do ComponentActivity, manual). */
class OverlayLifecycleOwner : LifecycleOwner, SavedStateRegistryOwner,
    ViewModelStoreOwner {
    private val lifecycleRegistry = LifecycleRegistry(this)
    private val savedStateRegistryController =
        SavedStateRegistryController.create(this)
    private val store = ViewModelStore()

    override val lifecycle: Lifecycle get() = lifecycleRegistry
    override val savedStateRegistry: SavedStateRegistry
        get() = savedStateRegistryController.savedStateRegistry
    override val viewModelStore: ViewModelStore get() = store

    fun performRestore(savedState: Bundle?) {
        savedStateRegistryController.performRestore(savedState)
    }

    fun handleLifecycleEvent(event: Lifecycle.Event) {
        lifecycleRegistry.handleLifecycleEvent(event)
    }
}

/** O overlay de CADA activity (uma editora por processo — a mapa por activity). */
private val overlays = HashMap<Activity, Pair<OverlayLifecycleOwner, Dialog>>()

object OverlayHost {

    /** Mostra (ou mantém) o overlay do editor na activity dada. */
    @JvmStatic   // a VvActivity (Java) chama por nome estático
    fun attach(activity: Activity) {
        if (overlays.containsKey(activity)) return   // já está de pé
        val owner = OverlayLifecycleOwner()
        owner.performRestore(null)
        owner.handleLifecycleEvent(Lifecycle.Event.ON_CREATE)

        val dialog = Dialog(activity)
        dialog.window?.let { w ->
            w.setBackgroundDrawable(ColorDrawable(Color.TRANSPARENT))
            w.setLayout(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.MATCH_PARENT,
            )
            // o overlay NÃO escurece o fundo (o viewport é a cena em vivo)
            w.clearFlags(WindowManager.LayoutParams.FLAG_DIM_BEHIND)
            // o IMMERSIVE é por janela: o overlay copia o da activity (a
            // engine afixa SYSTEM_UI_FLAG_* no onAppCmd — sem isto as barras
            // do sistema voltavam por cima do editor)
            @Suppress("DEPRECATION")
            w.decorView.systemUiVisibility =
                activity.window.decorView.systemUiVisibility
        }
        val compose = ComposeView(activity).apply {
            setContent {
                IllusionTheme {
                    EditorOverlayScreen(
                        modifier = Modifier.fillMaxSize(),
                    )
                }
            }
        }
        // os owners no DECOR do diálogo (o ComposeView procura por aqui)
        val decor = dialog.window?.decorView
        if (decor != null) {
            // os owners no DECOR do diálogo (o ComposeView procura por
            // aqui; as três EXTENSÕES do androidx.lifecycle — o padrão do
            // ComponentActivity desde a lifecycle 2.8)
            decor.setViewTreeLifecycleOwner(owner)
            decor.setViewTreeViewModelStoreOwner(owner)
            decor.setViewTreeSavedStateRegistryOwner(owner)
        }
        dialog.setContentView(
            compose,
            ViewGroup.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.MATCH_PARENT,
            ),
        )
        dialog.setCancelable(false)   // o voltar é tratado DENTRO do editor
        dialog.show()

        owner.handleLifecycleEvent(Lifecycle.Event.ON_RESUME)
        overlays[activity] = owner to dialog

        // a ponte acorda com o overlay (o poll + o primeiro snapshot)
        EditorClient.start()
        // os painéis C++ cedem o lugar à UI reconstruída (o fallback devolve)
        EditorClient.send("setOverlay", "on" to true)
    }

    @JvmStatic
    fun detach(activity: Activity) {
        val pair = overlays[activity] ?: return
        val (owner, dialog) = pair
        owner.handleLifecycleEvent(Lifecycle.Event.ON_PAUSE)
        try {
            dialog.dismiss()
        } catch (_: Throwable) {
        }
        owner.handleLifecycleEvent(Lifecycle.Event.ON_DESTROY)
        overlays.remove(activity)
    }

    @JvmStatic
    fun destroy(activity: Activity) {
        detach(activity)
        EditorClient.stop()
    }
}
