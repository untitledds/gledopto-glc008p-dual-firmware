"""GLEDOPTO GL-C-008P dual-channel firmware custom quirk.

Adds built-in firmware effect selection to the RGB light entity:
rainbow, breathe, fire, candle, police, strobe, party, lightning, music.
Effects are selected by writing manufacturer-specific attribute 0xE000
on the Color cluster; 0xE001 controls speed.
"""

from __future__ import annotations

import logging
from typing import Any, Final

from zha.application.platforms.light import Light
import zigpy.types as t
from zigpy.zcl import foundation
from zigpy.zcl.clusters.general import OnOff
from zigpy.zcl.clusters.lighting import Color
from zigpy.zcl.foundation import BaseAttributeDefs, ZCLAttributeDef

from zhaquirks.builder import QuirkBuilder
from zhaquirks.clusters import CustomCluster

_LOGGER = logging.getLogger(__name__)

ENDPOINT_ID: Final = 11
MANUFACTURER_CODE: Final = 0x124F
EFFECT_OFF: Final = "off"
EFFECT_COLORLOOP: Final = "colorloop"

# Generated from effects/effects.json by tools/gen_effects.py
EFFECTS: Final = {
    2: "rainbow",
    3: "breathe",
    4: "fire",
    5: "candle",
    6: "police",
    7: "strobe",
    8: "party",
    9: "lightning",
    10: "music",
    11: "plavno",
}
CUSTOM_EFFECT_NAMES: Final = tuple(EFFECTS.values()) + ("tv",)
CUSTOM_EFFECT_VALUES: Final = {name: value for value, name in EFFECTS.items()}
CUSTOM_EFFECT_VALUES["tv"] = 10  # external TV ambilight driver (same controller mode as music)
CUSTOM_EFFECT_VALUES[EFFECT_OFF] = 0


class GledoptoDualColorCluster(CustomCluster, Color):
    """Color cluster with GLEDOPTO effect attributes."""

    class AttributeDefs(Color.AttributeDefs):
        """Attribute definitions."""

        effect_mode: Final = ZCLAttributeDef(
            id=0xE000,
            type=t.enum8,
            access="rw",
            manufacturer_code=MANUFACTURER_CODE,
        )
        effect_speed: Final = ZCLAttributeDef(
            id=0xE001,
            type=t.uint8_t,
            access="rw",
            manufacturer_code=MANUFACTURER_CODE,
        )
        effect_param: Final = ZCLAttributeDef(
            id=0xE002,
            type=t.uint8_t,
            access="rw",
            manufacturer_code=MANUFACTURER_CODE,
        )


class GledoptoDualLight(Light):
    """Light entity with firmware effect list."""

    def recompute_capabilities(self) -> None:
        """Expose firmware effects in effect_list."""
        super().recompute_capabilities()
        effects = list(self._effect_list or [EFFECT_OFF])
        for name in CUSTOM_EFFECT_NAMES:
            if name not in effects:
                effects.append(name)
        self._effect_list = effects

        cluster = self.endpoint.zigpy_endpoint.in_clusters.get(Color.cluster_id)
        if cluster is not None:
            value = cluster.get(0xE000)
            if isinstance(value, int) and value in EFFECTS:
                self._effect = EFFECTS[value]

    async def _write_effect(self, value: int) -> None:
        cluster = self._color_cluster
        if cluster is None:
            return
        try:
            await cluster.write_attributes(
                {0xE000: value}, manufacturer=MANUFACTURER_CODE
            )
        except Exception:  # noqa: BLE001
            _LOGGER.exception("Failed to write GLEDOPTO effect %s", value)

    async def async_turn_on(
        self,
        *,
        transition: float | None = None,
        brightness: int | None = None,
        effect: str | None = None,
        flash: Any = None,
        color_temp: int | None = None,
        xy_color: tuple[float, float] | None = None,
    ) -> None:
        """Handle custom effects in addition to the standard colorloop."""
        if effect in CUSTOM_EFFECT_VALUES:
            await super().async_turn_on(
                transition=transition,
                brightness=brightness,
                effect=EFFECT_OFF if effect == EFFECT_OFF else None,
                flash=flash,
                color_temp=color_temp,
                xy_color=xy_color,
            )
            await self._write_effect(CUSTOM_EFFECT_VALUES[effect])
            self._effect = effect
            self.maybe_emit_state_changed_event()
            return

        if (
            effect is None
            and self._effect in CUSTOM_EFFECT_NAMES
            and self._effect not in ("music", "tv")
            and (xy_color is not None or color_temp is not None)
        ):
            await self._write_effect(0)
            self._effect = EFFECT_OFF

        await super().async_turn_on(
            transition=transition,
            brightness=brightness,
            effect=effect,
            flash=flash,
            color_temp=color_temp,
            xy_color=xy_color,
        )


(
    QuirkBuilder("GLEDOPTO", "GL-C-008P")
    .replaces(GledoptoDualColorCluster, endpoint_id=ENDPOINT_ID)
    .replaces_entity(
        Light,
        GledoptoDualLight,
        endpoint_id=ENDPOINT_ID,
        cluster_id=OnOff.cluster_id,
    )
    .number(
        attribute_name=GledoptoDualColorCluster.AttributeDefs.effect_speed.name,
        cluster_id=Color.cluster_id,
        endpoint_id=ENDPOINT_ID,
        min_value=1,
        max_value=255,
        step=1,
        translation_key="effect_speed",
        fallback_name="Effect speed",
    )
    .number(
        attribute_name=GledoptoDualColorCluster.AttributeDefs.effect_param.name,
        cluster_id=Color.cluster_id,
        endpoint_id=ENDPOINT_ID,
        min_value=0,
        max_value=255,
        step=1,
        translation_key="effect_intensity",
        fallback_name="Effect intensity",
    )
    .add_to_registry()
)
