package io.github.francescaclementine.blink

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import io.github.francescaclementine.blink.ui.theme.BlinkAccent
import io.github.francescaclementine.blink.ui.theme.BlinkBg
import io.github.francescaclementine.blink.ui.theme.BlinkBorder
import io.github.francescaclementine.blink.ui.theme.BlinkText
import io.github.francescaclementine.blink.ui.theme.BlinkTextMuted
import io.github.francescaclementine.blink.core.HydrationDefaults

@Composable
fun HydrationActivity(
    enabled: Boolean,
    totalMl: Int,
    goalMl: Int,
    onEnabledChange: (Boolean) -> Unit,
    onGoalChange: (Int) -> Unit,
    onAddGlass: (Int) -> Unit,
) {
    Column(
        modifier = Modifier
            .fillMaxSize()
            .verticalScroll(rememberScrollState())
            .padding(20.dp),
        verticalArrangement = Arrangement.spacedBy(16.dp),
    ) {
        Text("Water", fontSize = 24.sp, fontWeight = FontWeight.SemiBold, color = BlinkText)

        BlinkCard {
            SwitchRow("Track water", enabled, onEnabledChange)
        }

        if (enabled) {
            BlinkCard {
                Column(verticalArrangement = Arrangement.spacedBy(14.dp)) {
                    Text("$totalMl ml", fontSize = 40.sp, fontWeight = FontWeight.SemiBold, color = BlinkText)
                    Text("of $goalMl ml today", fontSize = 13.sp, color = BlinkTextMuted)
                    LinearProgressIndicator(
                        progress = { (totalMl.toFloat() / goalMl).coerceIn(0f, 1f) },
                        modifier = Modifier.fillMaxWidth(),
                        color = BlinkAccent,
                        trackColor = BlinkBorder,
                    )
                    Button(
                        onClick = { onAddGlass(HydrationDefaults.GLASS_ML) },
                        modifier = Modifier.fillMaxWidth(),
                        colors = ButtonDefaults.buttonColors(containerColor = BlinkAccent, contentColor = BlinkBg),
                    ) {
                        Text("Add ${HydrationDefaults.GLASS_ML} ml")
                    }
                }
            }

            BlinkCard {
                StepperRow(
                    label = "Daily goal",
                    valueLabel = "$goalMl",
                    onMinus = {
                        onGoalChange(
                            (goalMl - HydrationDefaults.GLASS_ML)
                                .coerceAtLeast(HydrationDefaults.MIN_GOAL_ML),
                        )
                    },
                    onPlus = {
                        onGoalChange(
                            (goalMl + HydrationDefaults.GLASS_ML)
                                .coerceAtMost(HydrationDefaults.MAX_GOAL_ML),
                        )
                    },
                )
            }
        }
    }
}