package com.nitanmarcel.isodriveui

import androidx.lifecycle.ViewModel
import androidx.lifecycle.viewModelScope
import com.nitanmarcel.isodriveui.data.IsoDriveRepository
import com.nitanmarcel.isodriveui.data.MountOptions
import com.nitanmarcel.isodriveui.data.Session
import com.nitanmarcel.isodriveui.data.ShellResult
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

data class IsoDriveUiState(
    val rootAvailable: Boolean? = null,
    val binaryInstalled: Boolean? = null,
    val session: Session? = null,
    val selectedFile: String? = null,
    val options: MountOptions = MountOptions(),
    val busy: Boolean = false,
    val log: List<String> = emptyList(),
)

class IsoDriveViewModel : ViewModel() {

    val repository = IsoDriveRepository()

    private val _uiState = MutableStateFlow(IsoDriveUiState())
    val uiState: StateFlow<IsoDriveUiState> = _uiState.asStateFlow()

    suspend fun observeSession() {
        val root = withContext(Dispatchers.IO) { repository.isRootAvailable() }
        val binary = root && withContext(Dispatchers.IO) { repository.isBinaryInstalled() }
        _uiState.update { it.copy(rootAvailable = root, binaryInstalled = binary) }
        if (!binary) return
        while (true) {
            if (!_uiState.value.busy) refreshSession()
            delay(2000)
        }
    }

    private suspend fun refreshSession() {
        val session = withContext(Dispatchers.IO) { repository.session() }
        _uiState.update { it.copy(session = session) }
    }

    fun selectFile(path: String) {
        _uiState.update { it.copy(selectedFile = path) }
    }

    fun updateOptions(options: MountOptions) {
        _uiState.update { it.copy(options = options) }
    }

    fun mount() {
        val file = _uiState.value.selectedFile ?: return
        val options = _uiState.value.options
        runCommand { repository.mount(file, options) }
    }

    fun unmount() {
        val session = _uiState.value.session ?: return
        runCommand { repository.unmount(restore = session != Session.IDLE) }
    }

    private fun runCommand(block: suspend () -> ShellResult) {
        if (_uiState.value.busy) return
        _uiState.update { it.copy(busy = true) }
        viewModelScope.launch {
            try {
                val result = withContext(Dispatchers.IO) { block() }
                val lines = if (result.success) result.output else listOf("USB command failed") + result.output
                _uiState.update { it.copy(log = lines) }
                refreshSession()
            } finally {
                _uiState.update { it.copy(busy = false) }
            }
        }
    }
}
