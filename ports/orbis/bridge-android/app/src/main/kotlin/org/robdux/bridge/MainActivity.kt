package org.robdux.bridge

import android.app.Activity
import android.app.AlertDialog
import android.content.Context
import android.content.Intent
import android.content.res.Configuration
import android.graphics.Color
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.os.Bundle
import android.text.InputFilter
import android.text.InputType
import android.text.TextUtils
import android.util.TypedValue
import android.view.Gravity
import android.view.View
import android.view.ViewGroup
import android.widget.Button
import android.widget.EditText
import android.widget.ImageView
import android.widget.LinearLayout
import android.widget.ProgressBar
import android.widget.ScrollView
import android.widget.TextView
import java.util.Locale

class MainActivity : Activity() {
    private lateinit var session: BridgeSession

    private lateinit var emptyCard: LinearLayout
    private lateinit var actionCard: LinearLayout
    private lateinit var selectedNameView: TextView
    private lateinit var selectedIpView: TextView
    private lateinit var startButton: Button
    private lateinit var progressRow: LinearLayout
    private lateinit var stageTextView: TextView
    private lateinit var cancelButton: Button
    private lateinit var resultCard: LinearLayout
    private lateinit var resultTitleView: TextView
    private lateinit var resultDetailView: TextView
    private lateinit var consolesSection: LinearLayout
    private lateinit var addConsoleButton: Button
    private lateinit var consoleListContainer: LinearLayout
    private lateinit var bridgeCard: LinearLayout
    private lateinit var bridgeNameView: TextView
    private lateinit var bridgeMetaView: TextView
    private lateinit var bridgeErrorView: TextView
    private lateinit var chooseBridgeButton: Button
    private lateinit var resetBridgeButton: Button

    companion object {
        private const val REQUEST_PICK_BRIDGE = 1001
    }

    private val colorBg = Color.parseColor("#070F1F")
    private val colorCard = Color.parseColor("#0F1B33")
    private val colorCardBorder = Color.parseColor("#1F345C")
    private val colorCardSelected = Color.parseColor("#13284D")
    private val colorMint = Color.parseColor("#51F4E3")
    private val colorTextPrimary = Color.parseColor("#F1F5F9")
    private val colorTextSecondary = Color.parseColor("#94A8C7")
    private val colorButtonText = Color.parseColor("#041322")
    private val colorDisabledBg = Color.parseColor("#1E304F")
    private val colorDisabledText = Color.parseColor("#7E93B5")
    private val colorSuccessBg = Color.parseColor("#0A2C2E")
    private val colorErrorBg = Color.parseColor("#2E151E")
    private val colorErrorBorder = Color.parseColor("#FF6B81")
    private val colorWarnBg = Color.parseColor("#2B2112")
    private val colorWarnBorder = Color.parseColor("#FFB74D")
    private val colorDangerText = Color.parseColor("#FF8A9A")

    override fun attachBaseContext(newBase: Context) {
        val saved = LocalStore(newBase).loadLanguage()
        if (saved == null) {
            super.attachBaseContext(newBase)
            return
        }
        val locale = Locale.forLanguageTag(saved)
        val config = Configuration(newBase.resources.configuration)
        config.setLocale(locale)
        super.attachBaseContext(newBase.createConfigurationContext(config))
    }

    @Suppress("DEPRECATION")
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setTheme(R.style.Theme_Robdux)

        session = (lastNonConfigurationInstance as? BridgeSession)
            ?: BridgeSession(applicationContext)

        setContentView(buildRootView())
        session.render = { render(it) }
        render(session.state)
    }

    @Suppress("DEPRECATION")
    override fun onRetainNonConfigurationInstance(): Any = session

    override fun onDestroy() {
        session.render = null
        if (!isChangingConfigurations) {
            session.close()
        }
        super.onDestroy()
    }

    @Suppress("DEPRECATION")
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        super.onActivityResult(requestCode, resultCode, data)
        if (requestCode == REQUEST_PICK_BRIDGE && resultCode == RESULT_OK) {
            val uri = data?.data ?: return
            session.importCustomBridge(uri)
        }
    }

    @Suppress("DEPRECATION")
    private fun pickCustomBridge() {
        if (session.state.busy) return
        val intent = Intent(Intent.ACTION_OPEN_DOCUMENT).apply {
            addCategory(Intent.CATEGORY_OPENABLE)
            type = "*/*"
            putExtra(Intent.EXTRA_MIME_TYPES, arrayOf("application/octet-stream", "*/*"))
        }
        startActivityForResult(intent, REQUEST_PICK_BRIDGE)
    }

    private fun buildRootView(): View {
        val scroll = ScrollView(this).apply {
            setBackgroundColor(colorBg)
            isFillViewport = true
            fitsSystemWindows = true
        }

        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(20), dp(18), dp(20), dp(28))
        }
        scroll.addView(
            root,
            ViewGroup.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT
            )
        )

        // Hero banner
        val banner = ImageView(this).apply {
            setImageResource(R.drawable.bridge_banner)
            contentDescription = getString(R.string.banner_description)
            scaleType = ImageView.ScaleType.CENTER_CROP
            background = roundedBg(colorCard, colorCardBorder, 16)
            clipToOutline = true
        }
        root.addView(
            banner,
            LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, dp(156)).apply {
                bottomMargin = dp(16)
            }
        )

        // Title row + language toggle
        val titleRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
        }
        titleRow.addView(
            TextView(this).apply {
                text = getString(R.string.app_name)
                setTextColor(colorTextPrimary)
                setTextSize(TypedValue.COMPLEX_UNIT_SP, 24f)
                typeface = Typeface.DEFAULT_BOLD
            },
            LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f)
        )
        val currentLang = resources.configuration.locales[0]?.language.orEmpty()
        val isSwedish = currentLang.startsWith("sv", ignoreCase = true)
        val langToggle = secondaryButton(if (isSwedish) "EN" else "SV") {
            LocalStore(applicationContext).saveLanguage(if (isSwedish) "en" else "sv")
            recreate()
        }.apply {
            minHeight = dp(34)
            setPadding(dp(12), dp(4), dp(12), dp(4))
        }
        titleRow.addView(langToggle)
        root.addView(
            titleRow,
            LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT
            )
        )
        root.addView(TextView(this).apply {
            text = getString(R.string.subtitle)
            setTextColor(colorTextSecondary)
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 14f)
            setPadding(0, dp(4), 0, dp(18))
        })

        // Empty state card
        emptyCard = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            background = roundedBg(colorCard, colorCardBorder, 16)
            setPadding(dp(20), dp(22), dp(20), dp(22))
        }
        emptyCard.addView(TextView(this).apply {
            text = getString(R.string.empty_title)
            setTextColor(colorTextPrimary)
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 18f)
            typeface = Typeface.DEFAULT_BOLD
        })
        emptyCard.addView(TextView(this).apply {
            text = getString(R.string.empty_body)
            setTextColor(colorTextSecondary)
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 14f)
            setPadding(0, dp(8), 0, dp(18))
        })
        emptyCard.addView(primaryButton(getString(R.string.add_ps4)) {
            showConsoleDialog(editing = null)
        })
        root.addView(
            emptyCard,
            LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT
            )
        )

        // Selected console + Start button card
        actionCard = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            background = roundedBg(colorCard, colorCardBorder, 16)
            setPadding(dp(18), dp(18), dp(18), dp(18))
        }
        actionCard.addView(TextView(this).apply {
            text = getString(R.string.selected_console_label).uppercase()
            setTextColor(colorMint)
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 11f)
            typeface = Typeface.DEFAULT_BOLD
            letterSpacing = 0.08f
        })
        selectedNameView = TextView(this).apply {
            setTextColor(colorTextPrimary)
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 20f)
            typeface = Typeface.DEFAULT_BOLD
            setPadding(0, dp(4), 0, dp(2))
        }
        actionCard.addView(selectedNameView)

        selectedIpView = TextView(this).apply {
            setTextColor(colorTextSecondary)
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 14f)
            typeface = Typeface.MONOSPACE
            setPadding(0, 0, 0, dp(16))
        }
        actionCard.addView(selectedIpView)

        startButton = primaryButton(getString(R.string.start_bridge)) {
            session.start()
        }
        actionCard.addView(startButton)

        progressRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setPadding(0, dp(14), 0, 0)
            visibility = View.GONE
        }
        val spinner = ProgressBar(this, null, android.R.attr.progressBarStyleSmall).apply {
            isIndeterminate = true
        }
        progressRow.addView(
            spinner,
            LinearLayout.LayoutParams(dp(20), dp(20)).apply { marginEnd = dp(10) }
        )
        stageTextView = TextView(this).apply {
            setTextColor(colorTextSecondary)
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 14f)
        }
        progressRow.addView(
            stageTextView,
            LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f)
        )
        cancelButton = secondaryButton(getString(R.string.cancel)) {
            session.cancel()
        }
        progressRow.addView(cancelButton)
        actionCard.addView(progressRow)

        root.addView(
            actionCard,
            LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT
            ).apply { bottomMargin = dp(14) }
        )

        // Result card (ephemeral per-attempt status)
        resultCard = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(16), dp(14), dp(16), dp(14))
            visibility = View.GONE
        }
        resultTitleView = TextView(this).apply {
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 16f)
            typeface = Typeface.DEFAULT_BOLD
        }
        resultDetailView = TextView(this).apply {
            setTextColor(colorTextPrimary)
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 13.5f)
            setPadding(0, dp(4), 0, 0)
        }
        resultCard.addView(resultTitleView)
        resultCard.addView(resultDetailView)
        root.addView(
            resultCard,
            LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT
            ).apply { bottomMargin = dp(18) }
        )

        // Saved consoles section
        consolesSection = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
        }
        val headerRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setPadding(0, 0, 0, dp(10))
        }
        headerRow.addView(
            TextView(this).apply {
                text = getString(R.string.consoles_heading)
                setTextColor(colorTextPrimary)
                setTextSize(TypedValue.COMPLEX_UNIT_SP, 16f)
                typeface = Typeface.DEFAULT_BOLD
            },
            LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f)
        )
        addConsoleButton = secondaryButton(getString(R.string.add_ps4_short)) {
            showConsoleDialog(editing = null)
        }
        headerRow.addView(addConsoleButton)
        consolesSection.addView(headerRow)

        consoleListContainer = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
        }
        consolesSection.addView(consoleListContainer)
        root.addView(
            consolesSection,
            LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT
            ).apply { bottomMargin = dp(14) }
        )

        // ABI bridge selector card (built-in v6 by default, optional custom .bin for future bridges)
        bridgeCard = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            background = roundedBg(colorCard, colorCardBorder, 14)
            setPadding(dp(16), dp(14), dp(16), dp(14))
        }
        bridgeCard.addView(TextView(this).apply {
            text = getString(R.string.bridge_heading).uppercase()
            setTextColor(colorMint)
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 11f)
            typeface = Typeface.DEFAULT_BOLD
            letterSpacing = 0.08f
        })
        bridgeNameView = TextView(this).apply {
            setTextColor(colorTextPrimary)
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 15f)
            typeface = Typeface.DEFAULT_BOLD
            setPadding(0, dp(4), 0, dp(2))
            maxLines = 1
            ellipsize = TextUtils.TruncateAt.MIDDLE
        }
        bridgeCard.addView(bridgeNameView)

        bridgeMetaView = TextView(this).apply {
            setTextColor(colorTextSecondary)
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 12.5f)
            typeface = Typeface.MONOSPACE
        }
        bridgeCard.addView(bridgeMetaView)

        bridgeErrorView = TextView(this).apply {
            text = getString(R.string.bridge_import_error)
            setTextColor(colorErrorBorder)
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 12.5f)
            setPadding(0, dp(8), 0, 0)
            visibility = View.GONE
        }
        bridgeCard.addView(bridgeErrorView)

        val bridgeActions = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            setPadding(0, dp(12), 0, 0)
        }
        chooseBridgeButton = secondaryButton(getString(R.string.choose_bridge)) {
            pickCustomBridge()
        }
        resetBridgeButton = secondaryButton(getString(R.string.reset_bridge)) {
            session.resetToBundledBridge()
        }
        bridgeActions.addView(
            chooseBridgeButton,
            LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT,
                ViewGroup.LayoutParams.WRAP_CONTENT
            ).apply { marginEnd = dp(10) }
        )
        bridgeActions.addView(resetBridgeButton)
        bridgeCard.addView(bridgeActions)

        root.addView(
            bridgeCard,
            LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT
            ).apply { topMargin = dp(4) }
        )

        return scroll
    }

    private fun render(state: ScreenState) {
        if (!state.loaded) {
            emptyCard.visibility = View.GONE
            actionCard.visibility = View.GONE
            resultCard.visibility = View.GONE
            consolesSection.visibility = View.GONE
            bridgeCard.visibility = View.GONE
            return
        }

        bridgeCard.visibility = View.VISIBLE
        renderBridgeCard(state)

        val consoles = state.consoles
        val selected = consoles.selected

        if (selected == null) {
            emptyCard.visibility = View.VISIBLE
            actionCard.visibility = View.GONE
            resultCard.visibility = View.GONE
            consolesSection.visibility = View.GONE
            return
        }

        emptyCard.visibility = View.GONE
        actionCard.visibility = View.VISIBLE
        consolesSection.visibility = View.VISIBLE

        selectedNameView.text = selected.name
        selectedIpView.text = selected.ip

        val retryLabel = state.report != null &&
            state.report.outcome != Outcome.ACTIVE &&
            state.report.outcome != Outcome.ALREADY_ACTIVE
        startButton.text = getString(if (retryLabel) R.string.try_again else R.string.start_bridge)
        startButton.isEnabled = !state.busy
        startButton.background = roundedBg(
            if (state.busy) colorDisabledBg else colorMint,
            if (state.busy) colorCardBorder else colorMint,
            12
        )
        startButton.setTextColor(if (state.busy) colorDisabledText else colorButtonText)

        if (state.busy && !state.importing) {
            progressRow.visibility = View.VISIBLE
            stageTextView.text = when (state.stage) {
                Stage.CHECKING, null -> getString(R.string.stage_checking)
                Stage.SENDING -> getString(R.string.stage_sending)
                Stage.CONFIRMING -> getString(R.string.stage_confirming)
            }
        } else {
            progressRow.visibility = View.GONE
        }

        addConsoleButton.isEnabled = !state.busy
        addConsoleButton.alpha = if (state.busy) 0.45f else 1f

        renderReport(state.report)
        renderConsoleList(consoles, state.busy)
    }

    private fun renderReport(report: StartReport?) {
        if (report == null) {
            resultCard.visibility = View.GONE
            return
        }
        resultCard.visibility = View.VISIBLE
        val fwSuffix = report.firmware?.let { " (FW ${formatFirmware(it)})" }.orEmpty()
        val name = report.console.name
        val ip = report.console.ip

        when (report.outcome) {
            Outcome.ACTIVE -> {
                resultCard.background = roundedBg(colorSuccessBg, colorMint, 14)
                resultTitleView.setTextColor(colorMint)
                resultTitleView.text = getString(R.string.status_active)
                resultDetailView.text = getString(R.string.detail_active, name, ip, fwSuffix)
            }
            Outcome.ALREADY_ACTIVE -> {
                resultCard.background = roundedBg(colorSuccessBg, colorMint, 14)
                resultTitleView.setTextColor(colorMint)
                resultTitleView.text = getString(R.string.status_already_active)
                resultDetailView.text = getString(R.string.detail_already_active, name, ip, fwSuffix)
            }
            Outcome.UNREACHABLE -> {
                resultCard.background = roundedBg(colorErrorBg, colorErrorBorder, 14)
                resultTitleView.setTextColor(colorErrorBorder)
                resultTitleView.text = getString(R.string.status_unreachable)
                resultDetailView.text = getString(R.string.detail_unreachable, name, ip)
            }
            Outcome.NETWORK -> {
                resultCard.background = roundedBg(colorErrorBg, colorErrorBorder, 14)
                resultTitleView.setTextColor(colorErrorBorder)
                resultTitleView.text = getString(R.string.status_unreachable)
                resultDetailView.text = getString(R.string.detail_network, name, ip)
            }
            Outcome.UNCONFIRMED -> {
                resultCard.background = roundedBg(colorWarnBg, colorWarnBorder, 14)
                resultTitleView.setTextColor(colorWarnBorder)
                resultTitleView.text = getString(R.string.status_unconfirmed)
                resultDetailView.text = getString(R.string.detail_unconfirmed, name, ip)
            }
            Outcome.CANCELLED -> {
                resultCard.background = roundedBg(colorWarnBg, colorWarnBorder, 14)
                resultTitleView.setTextColor(colorWarnBorder)
                resultTitleView.text = getString(R.string.status_cancelled)
                resultDetailView.text = getString(R.string.detail_cancelled, name, ip)
            }
            Outcome.PAYLOAD_ERROR -> {
                resultCard.background = roundedBg(colorErrorBg, colorErrorBorder, 14)
                resultTitleView.setTextColor(colorErrorBorder)
                resultTitleView.text = getString(R.string.status_unconfirmed)
                resultDetailView.text = getString(R.string.detail_payload_error)
            }
        }
    }

    private fun renderConsoleList(consoles: Consoles, busy: Boolean) {
        consoleListContainer.removeAllViews()
        for (console in consoles.entries) {
            val isSelected = console.ip == consoles.selectedIp
            val row = LinearLayout(this).apply {
                orientation = LinearLayout.HORIZONTAL
                gravity = Gravity.CENTER_VERTICAL
                background = roundedBg(
                    if (isSelected) colorCardSelected else colorCard,
                    if (isSelected) colorMint else colorCardBorder,
                    14
                )
                setPadding(dp(14), dp(12), dp(10), dp(12))
                isClickable = !busy
                isFocusable = !busy
                alpha = if (busy && !isSelected) 0.55f else 1f
                setOnClickListener {
                    if (!busy) session.select(console)
                }
            }

            // Selection dot
            val dot = View(this).apply {
                background = GradientDrawable().apply {
                    shape = GradientDrawable.OVAL
                    setColor(if (isSelected) colorMint else Color.TRANSPARENT)
                    setStroke(dp(2), if (isSelected) colorMint else colorTextSecondary)
                }
            }
            row.addView(dot, LinearLayout.LayoutParams(dp(14), dp(14)).apply { marginEnd = dp(12) })

            val infoCol = LinearLayout(this).apply {
                orientation = LinearLayout.VERTICAL
            }
            infoCol.addView(TextView(this).apply {
                text = console.name
                setTextColor(colorTextPrimary)
                setTextSize(TypedValue.COMPLEX_UNIT_SP, 15.5f)
                typeface = if (isSelected) Typeface.DEFAULT_BOLD else Typeface.DEFAULT
                maxLines = 1
                ellipsize = TextUtils.TruncateAt.END
            })
            infoCol.addView(TextView(this).apply {
                text = console.ip
                setTextColor(colorTextSecondary)
                setTextSize(TypedValue.COMPLEX_UNIT_SP, 13f)
                typeface = Typeface.MONOSPACE
            })
            row.addView(
                infoCol,
                LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f)
            )

            val editBtn = textActionButton(getString(R.string.edit), colorMint, !busy) {
                showConsoleDialog(editing = console)
            }
            val removeBtn = textActionButton(getString(R.string.remove), colorDangerText, !busy) {
                showRemoveDialog(console)
            }
            row.addView(editBtn)
            row.addView(removeBtn)

            consoleListContainer.addView(
                row,
                LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT,
                    ViewGroup.LayoutParams.WRAP_CONTENT
                ).apply { bottomMargin = dp(10) }
            )
        }
    }

    private fun showConsoleDialog(editing: Console?) {
        if (session.state.busy) return

        val container = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(22), dp(14), dp(22), dp(6))
        }

        container.addView(TextView(this).apply {
            text = getString(R.string.field_name)
            setTextColor(colorTextSecondary)
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 12.5f)
        })
        val nameInput = EditText(this).apply {
            hint = getString(R.string.hint_name)
            setText(editing?.name.orEmpty())
            inputType = InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_FLAG_CAP_SENTENCES
            filters = arrayOf(InputFilter.LengthFilter(Console.NAME_LIMIT))
            setSingleLine(true)
        }
        container.addView(
            nameInput,
            LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT
            ).apply { bottomMargin = dp(12) }
        )

        container.addView(TextView(this).apply {
            text = getString(R.string.field_ip)
            setTextColor(colorTextSecondary)
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 12.5f)
        })
        val ipInput = EditText(this).apply {
            hint = getString(R.string.hint_ip)
            setText(editing?.ip.orEmpty())
            inputType = InputType.TYPE_CLASS_PHONE
            typeface = Typeface.MONOSPACE
            setSingleLine(true)
        }
        container.addView(ipInput)

        val errorView = TextView(this).apply {
            setTextColor(colorErrorBorder)
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 13f)
            setPadding(0, dp(10), 0, 0)
            visibility = View.GONE
        }
        container.addView(errorView)

        val dialog = AlertDialog.Builder(this)
            .setTitle(if (editing == null) R.string.dialog_add_title else R.string.dialog_edit_title)
            .setView(container)
            .setNegativeButton(R.string.cancel, null)
            .setPositiveButton(R.string.save, null)
            .create()

        dialog.setOnShowListener {
            dialog.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener {
                val name = nameInput.text.toString().trim()
                val ip = ipInput.text.toString().trim()
                val current = session.state.consoles

                when {
                    !Console.validName(name) -> {
                        errorView.text = getString(R.string.error_name)
                        errorView.visibility = View.VISIBLE
                    }
                    privateAddress(ip) == null -> {
                        errorView.text = getString(R.string.error_ip)
                        errorView.visibility = View.VISIBLE
                    }
                    current.entries.any { it.ip == ip && it != editing } -> {
                        errorView.text = getString(R.string.error_duplicate_ip)
                        errorView.visibility = View.VISIBLE
                    }
                    else -> {
                        session.save(current.save(Console(name, ip), replacing = editing))
                        dialog.dismiss()
                    }
                }
            }
        }
        dialog.show()
    }

    private fun showRemoveDialog(console: Console) {
        if (session.state.busy) return
        AlertDialog.Builder(this)
            .setTitle(R.string.remove_title)
            .setMessage(getString(R.string.remove_message, console.name, console.ip))
            .setNegativeButton(R.string.cancel, null)
            .setPositiveButton(R.string.remove) { _, _ ->
                session.save(session.state.consoles.remove(console))
            }
            .show()
    }

    private fun primaryButton(label: String, onClick: () -> Unit): Button = Button(this).apply {
        text = label
        isAllCaps = false
        setTextColor(colorButtonText)
        setTextSize(TypedValue.COMPLEX_UNIT_SP, 16f)
        typeface = Typeface.DEFAULT_BOLD
        background = roundedBg(colorMint, colorMint, 12)
        minHeight = dp(52)
        setPadding(dp(18), dp(12), dp(18), dp(12))
        setOnClickListener { onClick() }
    }

    private fun secondaryButton(label: String, onClick: () -> Unit): Button = Button(this).apply {
        text = label
        isAllCaps = false
        setTextColor(colorMint)
        setTextSize(TypedValue.COMPLEX_UNIT_SP, 13.5f)
        typeface = Typeface.DEFAULT_BOLD
        background = roundedBg(colorCard, colorCardBorder, 10)
        minHeight = dp(38)
        minWidth = 0
        setPadding(dp(12), dp(6), dp(12), dp(6))
        setOnClickListener { onClick() }
    }

    private fun textActionButton(
        label: String,
        color: Int,
        enabled: Boolean,
        onClick: () -> Unit
    ): TextView = TextView(this).apply {
        text = label
        setTextColor(color)
        setTextSize(TypedValue.COMPLEX_UNIT_SP, 13f)
        typeface = Typeface.DEFAULT_BOLD
        setPadding(dp(10), dp(8), dp(8), dp(8))
        isEnabled = enabled
        isClickable = enabled
        alpha = if (enabled) 1f else 0.4f
        setOnClickListener { if (enabled) onClick() }
    }

    private fun roundedBg(fillColor: Int, strokeColor: Int, radiusDp: Int): GradientDrawable =
        GradientDrawable().apply {
            shape = GradientDrawable.RECTANGLE
            cornerRadius = dp(radiusDp).toFloat()
            setColor(fillColor)
            setStroke(dp(1), strokeColor)
        }

    private fun renderBridgeCard(state: ScreenState) {
        val info = state.bridgeInfo
        bridgeNameView.text = if (state.importing) {
            getString(R.string.bridge_importing)
        } else if (info.isBundled) {
            getString(R.string.bridge_bundled_label)
        } else {
            getString(R.string.bridge_custom_label, info.displayName)
        }
        bridgeMetaView.text = getString(
            R.string.bridge_meta,
            formatSize(info.size),
            info.sha256.take(8)
        )
        bridgeErrorView.visibility = if (state.importError) View.VISIBLE else View.GONE
        chooseBridgeButton.isEnabled = !state.busy
        chooseBridgeButton.alpha = if (state.busy) 0.45f else 1f
        resetBridgeButton.visibility = if (info.isBundled) View.GONE else View.VISIBLE
        resetBridgeButton.isEnabled = !state.busy
        resetBridgeButton.alpha = if (state.busy) 0.45f else 1f
    }

    private fun formatSize(bytes: Int): String = when {
        bytes >= 1024 * 1024 -> String.format(Locale.US, "%.2f MB", bytes / (1024.0 * 1024.0))
        else -> String.format(Locale.US, "%.0f KB", bytes / 1024.0)
    }

    private fun formatFirmware(raw: Int): String = "%d.%02d".format(raw / 100, raw % 100)

    private fun dp(value: Int): Int =
        TypedValue.applyDimension(
            TypedValue.COMPLEX_UNIT_DIP,
            value.toFloat(),
            resources.displayMetrics
        ).toInt()
}
