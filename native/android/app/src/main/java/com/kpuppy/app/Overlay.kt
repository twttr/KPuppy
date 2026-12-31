package com.kpuppy.app

import android.app.Activity
import android.view.ViewGroup
import androidx.compose.ui.platform.ComposeView
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.LifecycleOwner
import androidx.lifecycle.LifecycleRegistry
import androidx.lifecycle.setViewTreeLifecycleOwner
import androidx.savedstate.SavedStateRegistryController
import androidx.savedstate.SavedStateRegistryOwner
import androidx.savedstate.setViewTreeSavedStateRegistryOwner

/** [Screen] over SDL's surface. SDL's activity is a plain one, so what Compose asks of AndroidX's is here. */
class Overlay(activity: Activity, takes: Takes) : LifecycleOwner, SavedStateRegistryOwner {
    fun interface Takes { fun taken(it: Taken?, covers: Boolean) }

    private val life = LifecycleRegistry(this)
    private val state = SavedStateRegistryController.create(this)
    override val lifecycle: Lifecycle get() = life
    override val savedStateRegistry get() = state.savedStateRegistry

    val view = ComposeView(activity).also {
        state.performRestore(null) // SDL's process doesn't outlive the screen's either
        activity.window.decorView.let { root -> // Compose asks the window's content for them, not only its own view
            root.setViewTreeLifecycleOwner(this)
            root.setViewTreeSavedStateRegistryOwner(this)
        }
        // shortcut: keys go to SDL, which knows only of Back over these views; a keyboard's arrows need the focus to be given to them
        it.descendantFocusability = ViewGroup.FOCUS_BLOCK_DESCENDANTS
        it.setContent { Screen(Views.shown, takes::taken) }
    }

    fun at(state: Lifecycle.State) { life.currentState = state }
}
