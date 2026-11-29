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
// ILLUSION 1.2.1 — A JANELA EM ECRÃ INTEIRO (a cura da falha 1.2.0 no
// C33: o Inspector solto no centro, faixas pretas de 64px, a viewport
// em fatia). O Dialog da 1.2.0 nascia com o tema POR DEFEITO da
// plataforma — uma janela FLUTUANTE que o WindowManager aperta à
// largura-padrão dos diálogos e cujo decor CONSUME os insets (a raiz
// Compose aplicava-os UMA SEGUNDA vez: os painéis fugiam das bordas).
// O par de sempre do Compose — DialogProperties(usePlatformDefaultWidth
// = false, decorFitsSystemWindows = false) — traduzido para o Dialog
// cru: o tema NÃO-flutuante translúcido (styles.xml, cutout shortEdges
// em values-v27) + setDecorFitsSystemWindows(false) (API 30+; pré-30 as
// flags LAYOUT_* no decorView) + MATCH_PARENT no setLayout. Os insets
// são aplicados UMA vez, na RAIZ Compose (EditorOverlayScreen) — nenhum
// painel ou janela volta a aplicá-los.
//
// Os OWNERS do View tree (lifecycle/savedstate/viewmodel) são
// implementados NA ACTIVITY (uma NativeActivity é uma Activity — o
// ComponentActivity faz isto internamente; aqui são ~60 linhas do mesmo
// padrão) e instalados no decor do diálogo — o ComposeView exige-os.

import android.app.Activity
import android.app.Dialog
import android.graphics.Color
import android.graphics.drawable.ColorDrawable
import android.os.Build
import android.os.Bundle
import android.view.View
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
import vv.goni.R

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
        overlays[activity]?.let { (owner, dialog) ->
            // Retorno do seletor SAF: a composição mantém o separador,
            // a pasta e o pedido de importação que ainda está em curso.
            dialog.show()
            owner.handleLifecycleEvent(Lifecycle.Event.ON_RESUME)
            return
        }
        val owner = OverlayLifecycleOwner()
        owner.performRestore(null)
        owner.handleLifecycleEvent(Lifecycle.Event.ON_CREATE)

        // 1.2.1 — O TEMA NÃO-FLUTUANTE (styles.xml): o MATCH_PARENT do
        // setLayout passa a valer o ECRÃ INTEIRO (o tema por defeito da
        // 1.2.0 fazia a janela FLUTUANTE — apertada à largura-padrão dos
        // diálogos e com o decor a consumir os insets)
        val dialog = Dialog(activity, R.style.Illusion_EditorOverlay)
        dialog.window?.let { w ->
            w.setBackgroundDrawable(ColorDrawable(Color.TRANSPARENT))
            w.setLayout(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.MATCH_PARENT,
            )
            // o overlay NÃO escurece o fundo (o viewport é a cena em vivo)
            w.clearFlags(WindowManager.LayoutParams.FLAG_DIM_BEHIND)
            // 1.2.1 — O DECOR NÃO CONSOME OS INSETS (o par Compose
            // decorFitsSystemWindows=false): quem os aplica é a RAIZ
            // Compose, UMA vez (safeDrawing no EditorOverlayScreen). Sem
            // isto o decor PADAVA status bar/cutout/nav bar e a raiz
            // voltava a aplicá-los — os insets DUPLICADOS empurravam os
            // painéis para dentro do ecrã (o «Inspector solto no centro»)
            if (Build.VERSION.SDK_INT >= 30) {
                w.setDecorFitsSystemWindows(false)
            } else {
                @Suppress("DEPRECATION")
                w.decorView.systemUiVisibility =
                    View.SYSTEM_UI_FLAG_LAYOUT_STABLE or
                    View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN or
                    View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
            }
            // 1.2.1 — o CUTOUT até às bordas (API 27+): sem shortEdges o
            // WindowManager recua a janela do notch em landscape e nascem
            // as «faixas pretas laterais» da 1.2.0
            if (Build.VERSION.SDK_INT >= 27) {
                w.attributes = w.attributes.apply {
                    layoutInDisplayCutoutMode =
                        WindowManager.LayoutParams
                            .LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES
                }
            }
            // o IMMERSIVE é por janela: o overlay copia o da activity (a
            // engine afixa SYSTEM_UI_FLAG_* no onAppCmd — sem isto as barras
            // do sistema voltavam por cima do editor)
            @Suppress("DEPRECATION")
            w.decorView.systemUiVisibility =
                activity.window.decorView.systemUiVisibility or
                    View.SYSTEM_UI_FLAG_LAYOUT_STABLE or
                    View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN or
                    View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
            // 1.2.1 — A INSTRUMENTAÇÃO da janela (o diagnóstico com
            // evidência: o tamanho REAL + a origem + os layoutParams)
            OverlayDiag.windowAttrs(
                "attach", w.attributes.width, w.attributes.height,
                w.attributes.gravity, w.attributes.layoutInDisplayCutoutMode,
            )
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

        // 1.2.1 — A INSTRUMENTAÇÃO (antes de mais NADA: a janela REAL que
        // o WindowManager deu — decor + insets que o decor vê; o post e o
        // 600ms apanham o estado POUSADO depois do primeiro layout)
        dialog.window?.decorView?.let { decor ->
            OverlayDiag.windowFrame("attach", decor)
            decor.rootWindowInsets?.let { OverlayDiag.decorInsets("attach", it) }
            decor.post {
                OverlayDiag.windowFrame("attach+post", decor)
                decor.rootWindowInsets?.let {
                    OverlayDiag.decorInsets("attach+post", it)
                }
            }
            decor.postDelayed({
                OverlayDiag.windowFrame("attach+600ms", decor)
                decor.rootWindowInsets?.let {
                    OverlayDiag.decorInsets("attach+600ms", it)
                }
            }, 600)
        }

        owner.handleLifecycleEvent(Lifecycle.Event.ON_RESUME)
        overlays[activity] = owner to dialog

        // a ponte acorda com o overlay (o poll + o primeiro snapshot)
        EditorClient.start()
        // os painéis C++ cedem o lugar à UI reconstruída (o fallback devolve)
        EditorClient.send("setOverlay", "on" to true)
    }

    @JvmStatic
    fun pauseForExternalPicker(activity: Activity) {
        overlays[activity]?.let { (owner, dialog) ->
            owner.handleLifecycleEvent(Lifecycle.Event.ON_PAUSE)
            dialog.hide()
        }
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
