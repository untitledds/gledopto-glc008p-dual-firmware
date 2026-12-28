/********************************************************************************************************
 * @file    zcl_colorCtrlCb.c
 *
 * @brief   This is the source file for zcl_colorCtrlCb
 *
 * @author  Zigbee Group
 * @date    2021
 *
 * @par     Copyright (c) 2021, Telink Semiconductor (Shanghai) Co., Ltd. ("TELINK")
 *
 *          Licensed under the Apache License, Version 2.0 (the "License");
 *          you may not use this file except in compliance with the License.
 *          You may obtain a copy of the License at
 *
 *              http://www.apache.org/licenses/LICENSE-2.0
 *
 *          Unless required by applicable law or agreed to in writing, software
 *          distributed under the License is distributed on an "AS IS" BASIS,
 *          WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *          See the License for the specific language governing permissions and
 *          limitations under the License.
 *******************************************************************************************************/

#if (__PROJECT_TL_DIMMABLE_LIGHT__)
/**********************************************************************
 * INCLUDES
 */
#include "tl_common.h"
#include "zb_api.h"
#include "zcl_include.h"
#include "sampleLight.h"
#include "sampleLightCtrl.h"

#include "app_ui.h"
#ifdef ZCL_LIGHT_COLOR_CONTROL

/**********************************************************************
 * TYPEDEFS
 */
typedef struct
{
	s32 stepHue256;
	u16 currentHue256;
	u16 hueRemainingTime;

	s32 stepSaturation256;
	u16 currentSaturation256;
	u16 saturationRemainingTime;

	s32 stepColorTemp256;
	u32 currentColorTemp256;
	u16 colorTempRemainingTime;
	u16 colorTempMinMireds;
	u16 colorTempMaxMireds;

	s32 stepX256;
	s32 stepY256;
	u32 currentX256;
	u32 currentY256;
	u16 xyRemainingTime;

	u32 currentEnhancedHue256;
	s32 stepEnhancedHue256;
	u16 enhancedHueRemainingTime;
} zcl_colorInfo_t;

/**********************************************************************
 * LOCAL VARIABLES
 */
static zcl_colorInfo_t colorInfo = {
	.stepHue256 = 0,
	.currentHue256 = 0,
	.hueRemainingTime = 0,

	.stepSaturation256 = 0,
	.currentSaturation256 = 0,
	.saturationRemainingTime = 0,

	.stepColorTemp256 = 0,
	.currentColorTemp256 = 0,
	.colorTempRemainingTime = 0,
	.colorTempMinMireds = 0,
	.colorTempMaxMireds = 0,
	
	.stepX256 = 0,
	.stepY256 = 0,
	.currentX256 = 0,
	.currentY256 = 0,
	.xyRemainingTime = 0,

	.currentEnhancedHue256 = 0,
	.stepEnhancedHue256 = 0,
	.enhancedHueRemainingTime = 0,
};

static ev_timer_event_t *colorTimerEvt = NULL;
static ev_timer_event_t *colorLoopTimerEvt = NULL;

/**********************************************************************
 * FUNCTIONS
 */
void sampleLight_updateColorMode(u8 colorMode);

/*********************************************************************
 * @fn      sampleLight_colorInit
 *
 * @brief
 *
 * @param   None
 *
 * @return  None
 */
void sampleLight_colorInit(void)
{
	zcl_lightColorCtrlAttr_t *pColor = zcl_colorAttrGet();

	colorInfo.currentHue256 = (u16)(pColor->currentHue) << 8;
	colorInfo.currentSaturation256 = (u16)(pColor->currentSaturation) << 8;
	colorInfo.currentColorTemp256 = (u32)(pColor->colorTemperatureMireds) << 8;
	colorInfo.currentX256 = (u32)(pColor->currentX) << 8;
	colorInfo.currentY256 = (u32)(pColor->currentY) << 8;
	colorInfo.currentEnhancedHue256 = (u32)(pColor->enhancedCurrentHue) << 8;

	colorInfo.hueRemainingTime = 0;
	colorInfo.saturationRemainingTime = 0;
	colorInfo.colorTempRemainingTime = 0;
	colorInfo.xyRemainingTime = 0;
	colorInfo.enhancedHueRemainingTime = 0;

	/* EP 11 is RGB colour only; white is controlled by EP 12. */
	pColor->colorMode = ZCL_COLOR_MODE_CURRENT_X_Y;
	pColor->enhancedColorMode = ZCL_COLOR_MODE_CURRENT_X_Y;
}

/*********************************************************************
 * @fn      sampleLight_updateColorMode
 *
 * @brief
 *
 * @param   ZCL_COLOR_MODE_CURRENT_HUE_SATURATION
 * 			ZCL_COLOR_MODE_CURRENT_X_Y
 * 			ZCL_COLOR_MODE_COLOR_TEMPERATURE_MIREDS
 * 			ZCL_ENHANCED_COLOR_MODE_CURRENT_HUE_SATURATION
 *
 * @return  None
 */
void sampleLight_updateColorMode(u8 colorMode)
{
	zcl_lightColorCtrlAttr_t *pColor = zcl_colorAttrGet();

	if (colorMode == ZCL_COLOR_MODE_CURRENT_X_Y)
	{
		led_off(LED_STATUS_R);
		led_on(LED_STATUS_G);
		led_off(LED_STATUS_B);
	}
	else if (colorMode == ZCL_COLOR_MODE_CURRENT_HUE_SATURATION)
	{
		if (pColor->enhancedColorMode == ZCL_ENHANCED_COLOR_MODE_CURRENT_HUE_SATURATION) {
			led_on(LED_STATUS_G);
		}

		led_off(LED_STATUS_R);
		led_off(LED_STATUS_G);
		led_on(LED_STATUS_B);
	}
	else if (colorMode == ZCL_COLOR_MODE_COLOR_TEMPERATURE_MIREDS)
	{
		led_on(LED_STATUS_R);
		led_off(LED_STATUS_G);
		led_off(LED_STATUS_B);
	}
	
}

/*********************************************************************
 * @fn      sampleLight_updateColor
 *
 * @brief
 *
 * @param   None
 *
 * @return  None
 */
void sampleLight_updateColor(void)
{
	zcl_lightColorCtrlAttr_t *pColor = zcl_colorAttrGet();
	zcl_levelAttr_t *pLevel = zcl_levelAttrGet();

	if (pColor->colorMode == ZCL_COLOR_MODE_CURRENT_X_Y)
	{
		hwLight_colorUpdate_XY2RGB(pColor->currentX, pColor->currentY, pLevel->curLevel);
	}
	else if (pColor->colorMode == ZCL_COLOR_MODE_CURRENT_HUE_SATURATION)
	{
		// If we are in the enhanced mode, we have to make use of the enhanced hue values!
		bool enhanced = pColor->enhancedColorMode == ZCL_ENHANCED_COLOR_MODE_CURRENT_HUE_SATURATION;
		hwLight_colorUpdate_HSV2RGB(enhanced ? pColor->enhancedCurrentHue : pColor->currentHue, pColor->currentSaturation, pLevel->curLevel, enhanced);
	}
	else if (pColor->colorMode == ZCL_COLOR_MODE_COLOR_TEMPERATURE_MIREDS)
	{
		/* Colour temperature is not exposed on EP 11; ignore. */
		(void)pLevel;
	}
}

/*********************************************************************
 * @fn      sampleLight_colorTimerEvtCb
 *
 * @brief
 *
 * @param   arg
 *
 * @return  0: timer continue on; -1: timer will be canceled
 */
static s32 sampleLight_colorTimerEvtCb(void *arg)
{
	zcl_lightColorCtrlAttr_t *pColor = zcl_colorAttrGet();

	// It is safe to use the enhanced mode here, because we control it ourselves.
	if ((pColor->enhancedColorMode == ZCL_COLOR_MODE_CURRENT_HUE_SATURATION) ||
		(pColor->enhancedColorMode == ZCL_ENHANCED_COLOR_MODE_CURRENT_HUE_SATURATION))
	{
		if (colorInfo.saturationRemainingTime)
		{
			light_applyUpdate(&pColor->currentSaturation, &colorInfo.currentSaturation256, &colorInfo.stepSaturation256, &colorInfo.saturationRemainingTime,
							  ZCL_COLOR_ATTR_SATURATION_MIN, ZCL_COLOR_ATTR_SATURATION_MAX, FALSE);
		}

		if (colorInfo.hueRemainingTime)
		{
			light_applyUpdate(&pColor->currentHue, &colorInfo.currentHue256, &colorInfo.stepHue256, &colorInfo.hueRemainingTime,
							  ZCL_COLOR_ATTR_HUE_MIN, ZCL_COLOR_ATTR_HUE_MAX, TRUE);
		}

		if (colorInfo.enhancedHueRemainingTime) 
		{
			light_applyUpdate_16(&pColor->enhancedCurrentHue, &colorInfo.currentEnhancedHue256, &colorInfo.stepEnhancedHue256, &colorInfo.enhancedHueRemainingTime,
							 ZCL_COLOR_ATTR_ENHANCED_HUE_MIN, ZCL_COLOR_ATTR_ENHANCED_HUE_MAX, TRUE);
		}
	}
	else if (pColor->enhancedColorMode == ZCL_COLOR_MODE_COLOR_TEMPERATURE_MIREDS)
	{
		if (colorInfo.colorTempRemainingTime)
		{
			light_applyUpdate_16(&pColor->colorTemperatureMireds, &colorInfo.currentColorTemp256, &colorInfo.stepColorTemp256, &colorInfo.colorTempRemainingTime,
								 colorInfo.colorTempMinMireds, colorInfo.colorTempMaxMireds, FALSE);
		}
	}
	else if (pColor->enhancedColorMode == ZCL_COLOR_MODE_CURRENT_X_Y)
	{
		if (colorInfo.xyRemainingTime)
		{
			light_applyXYUpdate_16(&pColor->currentX, &colorInfo.currentX256, &colorInfo.stepX256, &pColor->currentY, &colorInfo.currentY256, &colorInfo.stepY256, 
								&colorInfo.xyRemainingTime,	ZCL_COLOR_ATTR_XY_MIN, ZCL_COLOR_ATTR_XY_MAX, FALSE);
		}
	}

	if (colorInfo.saturationRemainingTime || colorInfo.hueRemainingTime || colorInfo.enhancedHueRemainingTime || colorInfo.colorTempRemainingTime || colorInfo.xyRemainingTime)
	{
		return 0;
	}
	else
	{
		colorTimerEvt = NULL;
		return -1;
	}
}

/*********************************************************************
 * @fn      sampleLight_colorTimerStop
 *
 * @brief
 *
 * @param   None
 *
 * @return  None
 */
static void sampleLight_colorTimerStop(void)
{
	if (colorTimerEvt)
	{
		TL_ZB_TIMER_CANCEL(&colorTimerEvt);
	}
}

/*********************************************************************
 * @fn      sampleLight_colorLoopTimerEvtCb
 *
 * @brief
 *
 * @param   arg
 *
 * @return  0: timer continue on; -1: timer will be canceled
 */
static s32 sampleLight_colorLoopTimerEvtCb(void *arg)
{
	zcl_lightColorCtrlAttr_t *pColor = zcl_colorAttrGet();

	if (pColor->colorLoopActive)
	{
		u32 ticks = (u32)pColor->colorLoopTime * 50; /* 20 ms tick -> 50 ticks/s */
		s32 step;
		s32 hue;

		if (ticks == 0)
		{
			ticks = 1;
		}
		step = (s32)(65536 / ticks);
		if (step == 0)
		{
			step = 1;
		}

		if (pColor->colorLoopDirection == COLOR_LOOP_SET_DECREMENT)
		{
			hue = (s32)pColor->enhancedCurrentHue - step;
		}
		else
		{
			hue = (s32)pColor->enhancedCurrentHue + step;
		}
		hue &= 0xFFFF;
		pColor->enhancedCurrentHue = (u16)hue;
		pColor->currentHue = (u8)(pColor->enhancedCurrentHue >> 8);
		pColor->colorMode = ZCL_COLOR_MODE_CURRENT_HUE_SATURATION;
		pColor->enhancedColorMode = ZCL_ENHANCED_COLOR_MODE_CURRENT_HUE_SATURATION;

		sampleLight_updateColor();
	}
	else
	{
		colorLoopTimerEvt = NULL;
		return -1;
	}

	return 0;
}

/*********************************************************************
 * @fn      sampleLight_colorLoopTimerStop
 *
 * @brief
 *
 * @param   None
 *
 * @return  None
 */
static void sampleLight_colorLoopTimerStop(void)
{
	if (colorLoopTimerEvt)
	{
		TL_ZB_TIMER_CANCEL(&colorLoopTimerEvt);
	}
}

/*********************************************************************
 * Built-in effects engine (EP 11 RGB strip)
 * Modes written through manufacturer attribute 0xE000 on Color cluster:
 * 0 off, 2 rainbow, 3 breathe, 4 fire, 5 candle, 6 police, 7 strobe,
 * 8 party, 9 lightning.
 * Speed attribute 0xE001: 1..255.
 */
#define EFFECT_MODE_OFF       0
#define EFFECT_MODE_RAINBOW   EFFECT_ID_RAINBOW
#define EFFECT_MODE_BREATHE   EFFECT_ID_BREATHE
#define EFFECT_MODE_FIRE      EFFECT_ID_FIRE
#define EFFECT_MODE_CANDLE    EFFECT_ID_CANDLE
#define EFFECT_MODE_POLICE    EFFECT_ID_POLICE
#define EFFECT_MODE_STROBE    EFFECT_ID_STROBE
#define EFFECT_MODE_PARTY     EFFECT_ID_PARTY
#define EFFECT_MODE_LIGHTNING EFFECT_ID_LIGHTNING
#define EFFECT_MODE_MUSIC     EFFECT_ID_MUSIC
#define EFFECT_MODE_PLAVNO    EFFECT_ID_PLAVNO

static ev_timer_event_t *effectTimerEvt = NULL;
static u8 effectMode = 0;
static u8 effectSaved = 0;
static u8 effectSavedColorMode = 0;
static u8 effectSavedEnhancedColorMode = 0;
static u8 effectSavedHue = 0;
static u8 effectSavedSat = 0;
static u16 effectSavedEnhancedHue = 0;
static u16 effectSavedX = 0;
static u16 effectSavedY = 0;
static u16 effectPhase = 0;
static u16 effectTickCnt = 0;
static u32 effectRng = 0x12345678UL;
static u16 effectHue = 0;
static u16 effectTargetHue = 0;
static u8 effectSat = 254;
static u8 effectTargetSat = 254;
static u8 effectLevel = 255;
static u8 effectTargetLevel = 255;
static u8 effectFlashLeft = 0;
static u16 effectGap = 0;

/* WLED/FastLED-inspired fire (Fire2012) single-zone simulation */
#define EFFECT_FIRE_CELLS 24
static u8 fireHeat[EFFECT_FIRE_CELLS];
/* Old-HA-script-style lively fire: fast random colour/brightness jumps */
static u16 fireLastTick = 0;
static u8 fireLevel = 255;
static u8 fireVis = 0;
static u8 fireVisSm = 0;
/* WLED-style candle brightness state */
static u8 candleS = 128;
static u8 candleTarget = 132;
static u8 candleStep = 1;
static u8 candleInit = 0;
/* WLED-style lightning strike state */
static u8 ltgOn = 0;
static u8 ltgFlashes = 0;
static u16 ltgGap = 0;

static u8 effectRand8(void)
{
	effectRng = effectRng * 1664525UL + 1013904223UL;
	return (u8)(effectRng >> 24);
}

static s32 sampleLight_effectTimerEvtCb(void *arg);

static void sampleLight_xyToHueSat(u16 xI, u16 yI, u16 *outHue, u8 *outSat)
{
	float x = xI / 65536.0f;
	float y = yI / 65536.0f;
	float z = 1.0f - x - y;
	float Y = 1.0f;
	float X = (y > 0.0001f) ? (x * Y) / y : 0.0f;
	float Z = (y > 0.0001f) ? (z * Y) / y : 0.0f;
	float r = max2(X * 3.2404542f + Y * -1.5371385f + Z * -0.4985314f, 0.0f);
	float g = max2(X * -0.9692660f + Y * 1.8760108f + Z * 0.0415560f, 0.0f);
	float b = max2(X * 0.0556434f + Y * -0.2040259f + Z * 1.0572252f, 0.0f);
	float mx = max3(r, g, b);
	float mn = min3(r, g, b);
	float d = mx - mn;
	float h = 0.0f;
	if (d > 0.0001f)
	{
		if (mx == r) h = 60.0f * ((g - b) / d);
		else if (mx == g) h = 60.0f * ((b - r) / d + 2.0f);
		else h = 60.0f * ((r - g) / d + 4.0f);
		if (h < 0.0f) h += 360.0f;
	}
	*outHue = (u16)((h / 360.0f) * 65535.0f);
	*outSat = (u8)(((mx > 0.0001f) ? ((d / mx) * 254.0f) : 0.0f));
}

static void effect_apply(void)
{
	zcl_lightColorCtrlAttr_t *pColor = zcl_colorAttrGet();
	zcl_levelAttr_t *pLevel = zcl_levelAttrGet();
	zcl_onOffAttr_t *pOnOff = zcl_onoffAttrGet();
	u8 baseLevel = pLevel->curLevel;
	u16 speed = g_zcl_effectSpeed;
	u16 hue = effectHue;
	u8 sat = effectSat;
	u8 level = baseLevel;
	u16 r;

	if (effectMode == EFFECT_MODE_OFF || effectMode == EFFECT_MODE_MUSIC || !pOnOff->onOff)
	{
		return;
	}

	effectTickCnt++;
	effectRng = effectRng * 1664525UL + 1013904223UL;
	r = (u16)(effectRng >> 16);

	switch (effectMode)
	{
	case EFFECT_MODE_RAINBOW:
	{
		u32 step = 16 + ((u32)speed * speed) / 40;
		if (step > 1000)
		{
			step = 1000;
		}
		effectHue = (u16)(effectHue + step);
		hue = effectHue;
		sat = (g_zcl_effectParam < 128) ? (u8)(((u16)g_zcl_effectParam * 254) / 128) : 254;
		level = baseLevel;
		break;
	}

	case EFFECT_MODE_BREATHE:
	{
		u16 tri;
		effectPhase = (u16)(effectPhase + 8 + speed * 2);
		tri = (effectPhase < 32768) ? (u16)(effectPhase * 2) : (u16)((65535 - effectPhase) * 2);
		hue = effectHue;
		sat = effectSat;
		level = (u8)(((u16)baseLevel * (55 + (195 * tri) / 65535)) / 255);
		break;
	}

	case EFFECT_MODE_PLAVNO:
	{
		/* Old HA lenta_plavno: slow pastel hue rotation (~48 s circle), 70% sat. */
		u32 step = 8 + ((u32)speed * 3) / 10;
		effectHue = (u16)(effectHue + step);
		hue = effectHue;
		sat = 178;
		level = (u8)(((u16)baseLevel * 180) / 255);
		break;
	}

	case EFFECT_MODE_FIRE:
	{
		/* Fire2012 heat simulation collapsed to one zone, mapped through the WLED
		 * lava/Fire palette (deep red -> red -> orange -> amber -> yellow -> white).
		 * Heat target updates every ~100 ms at default speed, but the visible
		 * palette position is smoothed every 20 ms tick so colours flow instead of
		 * jumping in square steps. */
		static const struct { u8 idx; u16 hue; u8 sat; u8 val; } firePal[] = {
			{  0,     0, 254,   0 }, /* black */
			{ 46,     0, 254,  77 }, /* dark red 77,0,0 */
			{ 96,     0, 254, 177 }, /* red 177,0,0 */
			{108,  1694, 242, 196 }, /* 196,38,9 */
			{119,  3176, 232, 215 }, /* 215,76,19 */
			{146,  4560, 223, 235 }, /* 235,115,29 */
			{174,  5716, 213, 255 }, /* 255,153,41 */
			{188,  6992, 213, 255 }, /* 255,178,41 */
			{202,  8319, 213, 255 }, /* 255,204,41 */
			{218,  9647, 213, 255 }, /* 255,230,41 */
			{234, 10922, 213, 255 }, /* 255,255,41 */
			{244, 10922, 112, 255 }, /* 255,255,143 */
			{255, 10922,   0, 255 }, /* white */
		};
		u16 stepEvery = (u16)(6 - ((u16)speed * 4) / 255);
		if (stepEvery < 2) stepEvery = 2;
		if (fireLastTick == 0 || (u16)(effectTickCnt - fireLastTick) >= stepEvery)
		{
			u8 coolMax = (u8)((((20 + speed / 3) * 16) / EFFECT_FIRE_CELLS) + 2);
			u8 i, k;
			u16 sum = 0;
			for (i = 0; i < EFFECT_FIRE_CELLS; i++)
			{
				u8 cool = coolMax ? (u8)(effectRand8() % coolMax) : 0;
				u8 minTemp = (i < 3) ? 16 : 0;
				u8 t = (fireHeat[i] > cool) ? (u8)(fireHeat[i] - cool) : 0;
				fireHeat[i] = (t < minTemp) ? minTemp : t;
			}
			for (k = EFFECT_FIRE_CELLS - 1; k >= 2; k--)
			{
				fireHeat[k] = (u8)((fireHeat[k - 1] + 2 * fireHeat[k - 2]) / 3);
			}
			if (effectRand8() < g_zcl_effectParam)
			{
				u8 y = effectRand8() % 3;
				u16 v = (u16)fireHeat[y] + 160 + (effectRand8() % 96);
				fireHeat[y] = (v > 255) ? 255 : (u8)v;
			}
			for (i = 0; i < 12; i++)
			{
				sum += fireHeat[i];
			}
			fireVis = (u8)((sum * 10) / 120);
			if (fireVis > 255) fireVis = 255;
			/* intensity: occasional warm spark flare (smoothed below) */
			if (effectRand8() < g_zcl_effectParam / 10)
			{
				fireVis = (u8)(200 + (effectRand8() % 40));
			}
			fireLastTick = effectTickCnt;
		}
		/* 20 ms exponential smoothing toward the target heat -> flowing colour */
		{
			s16 diff = (s16)fireVis - (s16)fireVisSm;
			fireVisSm = (u8)((s16)fireVisSm + diff / 3);
			if (diff > 0 && fireVisSm < fireVis && diff < 3) fireVisSm = fireVis;
			if (diff < 0 && fireVisSm > fireVis && diff > -3) fireVisSm = fireVis;
		}
		{
			u8 seg = 1;
			u16 h, sat, val;
			u16 vis = fireVisSm;
			while (seg < 12 && firePal[seg].idx < vis)
			{
				seg++;
			}
			{
				u16 i0 = firePal[seg - 1].idx;
				u16 i1 = firePal[seg].idx;
				u16 d = (i1 > i0) ? (i1 - i0) : 1;
				u16 f = (vis > i0) ? (vis - i0) : 0;
				h = firePal[seg - 1].hue + (u16)(((s32)firePal[seg].hue - firePal[seg - 1].hue) * (s32)f / (s32)d);
				sat = firePal[seg - 1].sat + (u16)(((s32)firePal[seg].sat - firePal[seg - 1].sat) * (s32)f / (s32)d);
				val = firePal[seg - 1].val + (u16)(((s32)firePal[seg].val - firePal[seg - 1].val) * (s32)f / (s32)d);
			}
			effectHue = h;
			effectSat = (u8)sat;
			fireLevel = (u8)(((u16)baseLevel * val) / 255);
		}
		hue = effectHue;
		sat = effectSat;
		level = fireLevel;
		break;
	}

	case EFFECT_MODE_CANDLE:
	{
		/* WLED candle: brightness target changes with fade steps; warm colour. */
		u8 newTarget = 0;
		u8 speedFactor = 4;
		if (!candleInit)
		{
			candleS = 128;
			candleTarget = 132 + (effectRand8() % 4);
			candleStep = 1;
			candleInit = 1;
		}
		if (candleTarget > candleS)
		{
			candleS = (u8)(candleS + candleStep);
			if (candleS >= candleTarget) newTarget = 1;
		}
		else
		{
			candleS = (candleS > candleStep) ? (u8)(candleS - candleStep) : 0;
			if (candleS <= candleTarget) newTarget = 1;
		}
		if (newTarget)
		{
			u16 valrange = 64 + ((u16)g_zcl_effectParam * 3) / 4;
			u16 rndval = valrange >> 1;
			u16 target;
			if (rndval == 0) rndval = 1;
			target = (effectRand8() % rndval) + (effectRand8() % rndval);
			if (target < (rndval >> 1))
			{
				target = (rndval >> 1) + (effectRand8() % rndval);
			}
			target += (255 - valrange);
			if (target > 255) target = 255;
			{
				u16 dif = (target > candleS) ? (target - candleS) : (candleS - target);
				if (speed > 200) speedFactor = 1;
				else if (speed > 99) speedFactor = 2;
				else if (speed > 49) speedFactor = 3;
				candleStep = (u8)(dif >> speedFactor);
				if (candleStep == 0) candleStep = 1;
			}
			candleTarget = (u8)target;
		}
		hue = (u16)(700 + (u16)candleS * 7);
		sat = 180;
		level = (u8)(((u16)baseLevel * candleS) / 255);
		effectHue = hue;
		effectSat = sat;
		break;
	}

	case EFFECT_MODE_POLICE:
	{
		u16 period = (u16)(12 + ((255 - speed) * 16) / 255);
		if (((effectTickCnt / period) & 1) == 0)
		{
			hue = 0;
			sat = 254;
		}
		else
		{
			hue = 43690;
			sat = 254;
		}
		level = baseLevel;
		break;
	}

	case EFFECT_MODE_STROBE:
	{
		u16 half = (u16)(1 + ((255 - speed) * 4) / 255);
		hue = 0;
		sat = 0;
		level = (((effectTickCnt / half) & 1) == 0) ? baseLevel : 0;
		break;
	}

	case EFFECT_MODE_PARTY:
	{
		u16 period = (u16)(4 + ((255 - speed) * 16) / 255);
		if ((effectTickCnt % period) == 0)
		{
			effectTargetHue = r;
		}
		effectHue = effectTargetHue;
		hue = effectHue;
		sat = 254;
		level = baseLevel;
		break;
	}

	case EFFECT_MODE_LIGHTNING:
	{
		u16 maxGap;
		u8 maxFlashes;
		hue = 43690; /* cool white/blue tint */
		sat = 24;
		if (ltgOn > 0)
		{
			ltgOn--;
			level = baseLevel;
			if (ltgOn == 0 && ltgFlashes == 0)
			{
				ltgGap = (u16)(20 + (effectRand8() % (30 + (255 - speed))));
			}
		}
		else if (ltgFlashes > 0)
		{
			if (ltgGap > 0)
			{
				ltgGap--;
				level = 0;
			}
			else
			{
				ltgOn = (u8)(1 + (effectRand8() % 2));
				ltgFlashes--;
				ltgGap = (u16)(2 + (effectRand8() % 4));
				level = baseLevel;
			}
		}
		else
		{
			level = 0;
			if (ltgGap > 0)
			{
				ltgGap--;
			}
			if (ltgGap == 0)
			{
				maxFlashes = (u8)(2 + ((u16)g_zcl_effectParam * 5) / 255);
				ltgFlashes = (u8)(2 + (effectRand8() % maxFlashes));
				ltgOn = (u8)(1 + (effectRand8() % 2));
				ltgFlashes--;
				ltgGap = (u16)(2 + (effectRand8() % 4));
				level = baseLevel;
			}
		}
		(void)maxGap;
		break;
	}

	default:
		return;
	}

	pColor->enhancedColorMode = ZCL_ENHANCED_COLOR_MODE_CURRENT_HUE_SATURATION;
	pColor->colorMode = ZCL_COLOR_MODE_CURRENT_HUE_SATURATION;
	pColor->enhancedCurrentHue = hue;
	pColor->currentHue = (u8)(hue >> 8);
	pColor->currentSaturation = sat;

	hwLight_colorUpdate_HSV2RGB(hue, sat, level, true);
}

static s32 sampleLight_effectTimerEvtCb(void *arg)
{
	if (effectMode == EFFECT_MODE_OFF)
	{
		effectTimerEvt = NULL;
		return -1;
	}

	effect_apply();
	return 0;
}

static void effect_stop_timer(void)
{
	if (effectTimerEvt)
	{
		TL_ZB_TIMER_CANCEL(&effectTimerEvt);
		effectTimerEvt = NULL;
	}
}

/* Called by the ZCL write hook after effect/speed attributes were updated. */
void sampleLight_effectAttrWritten(void)
{
	zcl_lightColorCtrlAttr_t *pColor = zcl_colorAttrGet();
	u8 mode = g_zcl_effectMode;

	if (mode != EFFECT_MODE_OFF && !effect_meta_valid(mode))
	{
		g_zcl_effectMode = EFFECT_MODE_OFF;
		mode = EFFECT_MODE_OFF;
	}

	if (mode == effectMode)
	{
		return;
	}

	if (mode == EFFECT_MODE_OFF)
	{
		if (effectMode != EFFECT_MODE_OFF)
		{
			effect_stop_timer();
			effectMode = EFFECT_MODE_OFF;
			if (effectSaved)
			{
				pColor->colorMode = effectSavedColorMode;
				pColor->enhancedColorMode = effectSavedEnhancedColorMode;
				pColor->currentHue = effectSavedHue;
				pColor->currentSaturation = effectSavedSat;
				pColor->enhancedCurrentHue = effectSavedEnhancedHue;
				pColor->currentX = effectSavedX;
				pColor->currentY = effectSavedY;
				effectSaved = 0;
			}
			light_fresh();
		}
		return;
	}

	/* stop standard color loop if running */
	if (pColor->colorLoopActive)
	{
		pColor->colorLoopActive = 0;
		sampleLight_colorLoopTimerStop();
	}

	if (mode == EFFECT_MODE_MUSIC)
	{
		/* external control mode: no internal animation, standard colour/level commands pass through */
		effect_stop_timer();
		if (effectSaved)
		{
			pColor->colorMode = effectSavedColorMode;
			pColor->enhancedColorMode = effectSavedEnhancedColorMode;
			pColor->currentHue = effectSavedHue;
			pColor->currentSaturation = effectSavedSat;
			pColor->enhancedCurrentHue = effectSavedEnhancedHue;
			pColor->currentX = effectSavedX;
			pColor->currentY = effectSavedY;
			effectSaved = 0;
			light_fresh();
		}
		effectMode = mode;
		return;
	}

	if (!effectSaved)
	{
		effectSavedColorMode = pColor->colorMode;
		effectSavedEnhancedColorMode = pColor->enhancedColorMode;
		effectSavedHue = pColor->currentHue;
		effectSavedSat = pColor->currentSaturation;
		effectSavedEnhancedHue = pColor->enhancedCurrentHue;
		effectSavedX = pColor->currentX;
		effectSavedY = pColor->currentY;
		effectSaved = 1;
	}

	if (effectMode == EFFECT_MODE_OFF || effectMode != mode)
	{
		effectPhase = 0;
		effectTickCnt = 0;
		effectFlashLeft = 0;
		effectGap = 0;
		effectRng = 0x12345678UL ^ ((u32)mode * 2654435761UL);
		if (pColor->colorMode == ZCL_COLOR_MODE_CURRENT_X_Y || pColor->enhancedColorMode == ZCL_COLOR_MODE_CURRENT_X_Y)
		{
			u16 startHue = 0;
			u8 startSat = 254;
			sampleLight_xyToHueSat(pColor->currentX, pColor->currentY, &startHue, &startSat);
			effectHue = startHue;
			effectSat = startSat ? startSat : 254;
		}
		else
		{
			if (pColor->colorMode == ZCL_ENHANCED_COLOR_MODE_CURRENT_HUE_SATURATION || pColor->enhancedColorMode == ZCL_ENHANCED_COLOR_MODE_CURRENT_HUE_SATURATION)
				effectHue = pColor->enhancedCurrentHue;
			else
				effectHue = ((u16)pColor->currentHue) << 8;
			effectSat = pColor->currentSaturation ? pColor->currentSaturation : 254;
		}
		effectTargetHue = effectHue;
		effectTargetSat = effectSat;
		effectLevel = 255;
		effectTargetLevel = 0;
		memset(fireHeat, 0, sizeof(fireHeat));
		fireVis = 0;
		fireVisSm = 0;
		candleS = 128;
		candleTarget = 132;
		candleStep = 1;
		candleInit = 0;
		ltgOn = 0;
		ltgFlashes = 0;
		ltgGap = 0;
	}

	effectMode = mode;
	pColor->colorMode = ZCL_COLOR_MODE_CURRENT_HUE_SATURATION;
	pColor->enhancedColorMode = ZCL_ENHANCED_COLOR_MODE_CURRENT_HUE_SATURATION;

	effect_stop_timer();
	effectTimerEvt = TL_ZB_TIMER_SCHEDULE(sampleLight_effectTimerEvtCb, NULL, ZCL_COLOR_CHANGE_INTERVAL);
	effect_apply();
}

static void effect_cancel_for_command(void)
{
	if (effectTimerEvt || effectMode != EFFECT_MODE_OFF)
	{
		effect_stop_timer();
		effectMode = EFFECT_MODE_OFF;
		effectSaved = 0;
		g_zcl_effectMode = EFFECT_MODE_OFF;
	}
}


/*********************************************************************
 * @fn      sampleLight_moveToHueProcess
 *
 * @brief
 *
 * @param   cmd
 *
 * @return  None
 */
static void sampleLight_moveToHueProcess(zcl_colorCtrlMoveToHueCmd_t *cmd)
{
	zcl_lightColorCtrlAttr_t *pColor = zcl_colorAttrGet();

	sampleLight_updateColorMode(ZCL_COLOR_MODE_CURRENT_HUE_SATURATION);

	pColor->colorMode = ZCL_COLOR_MODE_CURRENT_HUE_SATURATION;
	pColor->enhancedColorMode = ZCL_COLOR_MODE_CURRENT_HUE_SATURATION;

	colorInfo.currentHue256 = (u16)(pColor->currentHue) << 8;

	s16 hueDiff = (s16)cmd->hue - pColor->currentHue;

	switch (cmd->direction)
	{
	case COLOR_CTRL_DIRECTION_SHORTEST_DISTANCE:
		if (hueDiff > (ZCL_COLOR_ATTR_HUE_MAX / 2))
		{
			hueDiff -= (ZCL_COLOR_ATTR_HUE_MAX + 1);
		}
		else if (hueDiff < -ZCL_COLOR_ATTR_HUE_MAX / 2)
		{
			hueDiff += (ZCL_COLOR_ATTR_HUE_MAX + 1);
		}
		break;
	case COLOR_CTRL_DIRECTION_LONGEST_DISTANCE:
		if ((hueDiff > 0) && (hueDiff < (ZCL_COLOR_ATTR_HUE_MAX / 2)))
		{
			hueDiff -= (ZCL_COLOR_ATTR_HUE_MAX + 1);
		}
		else if ((hueDiff < 0) && (hueDiff > -ZCL_COLOR_ATTR_HUE_MAX / 2))
		{
			hueDiff += (ZCL_COLOR_ATTR_HUE_MAX + 1);
		}
		break;
	case COLOR_CTRL_DIRECTION_UP:
		if (hueDiff < 0)
		{
			hueDiff += ZCL_COLOR_ATTR_HUE_MAX;
		}
		break;
	case COLOR_CTRL_DIRECTION_DOWN:
		if (hueDiff > 0)
		{
			hueDiff -= ZCL_COLOR_ATTR_HUE_MAX;
		}
		break;
	default:
		break;
	}

	colorInfo.hueRemainingTime = (cmd->transitionTime == 0) ? 1 : INTERP_STEPS_FROM_ONE_TENTH(cmd->transitionTime, ZCL_COLOR_CHANGE_INTERVAL);
	colorInfo.stepHue256 = ((s32)hueDiff) << 8;
	colorInfo.stepHue256 /= (s32)colorInfo.hueRemainingTime;

	light_applyUpdate(&pColor->currentHue, &colorInfo.currentHue256, &colorInfo.stepHue256, &colorInfo.hueRemainingTime,
					  ZCL_COLOR_ATTR_HUE_MIN, ZCL_COLOR_ATTR_HUE_MAX, TRUE);
	
	sampleLight_colorTimerStop();
	if (colorInfo.hueRemainingTime)
	{
		colorTimerEvt = TL_ZB_TIMER_SCHEDULE(sampleLight_colorTimerEvtCb, NULL, ZCL_COLOR_CHANGE_INTERVAL);
	}
}

/*********************************************************************
 * @fn      sampleLight_moveHueProcess
 *
 * @brief
 *
 * @param   cmd
 *
 * @return  None
 */
static void sampleLight_moveHueProcess(zcl_colorCtrlMoveHueCmd_t *cmd)
{
	zcl_lightColorCtrlAttr_t *pColor = zcl_colorAttrGet();

	sampleLight_updateColorMode(ZCL_COLOR_MODE_CURRENT_HUE_SATURATION);

	pColor->colorMode = ZCL_COLOR_MODE_CURRENT_HUE_SATURATION;
	pColor->enhancedColorMode = ZCL_COLOR_MODE_CURRENT_HUE_SATURATION;

	colorInfo.currentHue256 = (u16)(pColor->currentHue) << 8;

	switch (cmd->moveMode)
	{
	case COLOR_CTRL_MOVE_STOP:
		colorInfo.stepHue256 = 0;
		colorInfo.hueRemainingTime = 0;
		break;
	case COLOR_CTRL_MOVE_UP:
		colorInfo.stepHue256 = (((s32)cmd->rate) << 8) / 10;
		colorInfo.hueRemainingTime = 0xFFFF;
		break;
	case COLOR_CTRL_MOVE_DOWN:
		colorInfo.stepHue256 = ((-(s32)cmd->rate) << 8) / 10;
		colorInfo.hueRemainingTime = 0xFFFF;
		break;
	default:
		break;
	}

	light_applyUpdate(&pColor->currentHue, &colorInfo.currentHue256, &colorInfo.stepHue256, &colorInfo.hueRemainingTime,
					  ZCL_COLOR_ATTR_HUE_MIN, ZCL_COLOR_ATTR_HUE_MAX, TRUE);

	sampleLight_colorTimerStop();
	if (colorInfo.hueRemainingTime)
	{
		colorTimerEvt = TL_ZB_TIMER_SCHEDULE(sampleLight_colorTimerEvtCb, NULL, ZCL_COLOR_CHANGE_INTERVAL);
	}
}

/*********************************************************************
 * @fn      sampleLight_stepHueProcess
 *
 * @brief
 *
 * @param   cmd
 *
 * @return  None
 */
static void sampleLight_stepHueProcess(zcl_colorCtrlStepHueCmd_t *cmd)
{
	zcl_lightColorCtrlAttr_t *pColor = zcl_colorAttrGet();

	sampleLight_updateColorMode(ZCL_COLOR_MODE_CURRENT_HUE_SATURATION);

	pColor->colorMode = ZCL_COLOR_MODE_CURRENT_HUE_SATURATION;
	pColor->enhancedColorMode = ZCL_COLOR_MODE_CURRENT_HUE_SATURATION;

	colorInfo.currentHue256 = (u16)(pColor->currentHue) << 8;

	colorInfo.hueRemainingTime = (cmd->transitionTime == 0) ? 1 : INTERP_STEPS_FROM_ONE_TENTH(cmd->transitionTime, ZCL_COLOR_CHANGE_INTERVAL);

	colorInfo.stepHue256 = (((s32)cmd->stepSize) << 8) / colorInfo.hueRemainingTime;

	switch (cmd->stepMode)
	{
	case COLOR_CTRL_STEP_MODE_UP:
		break;
	case COLOR_CTRL_STEP_MODE_DOWN:
		colorInfo.stepHue256 = -colorInfo.stepHue256;
		break;
	default:
		break;
	}

	light_applyUpdate(&pColor->currentHue, &colorInfo.currentHue256, &colorInfo.stepHue256, &colorInfo.hueRemainingTime,
					  ZCL_COLOR_ATTR_HUE_MIN, ZCL_COLOR_ATTR_HUE_MAX, TRUE);

	sampleLight_colorTimerStop();
	if (colorInfo.hueRemainingTime)
	{
		colorTimerEvt = TL_ZB_TIMER_SCHEDULE(sampleLight_colorTimerEvtCb, NULL, ZCL_COLOR_CHANGE_INTERVAL);
	}
}

/*********************************************************************
 * @fn      sampleLight_moveToSaturationProcess
 *
 * @brief
 *
 * @param   cmd
 *
 * @return  None
 */
static void sampleLight_moveToSaturationProcess(zcl_colorCtrlMoveToSaturationCmd_t *cmd, bool preserveMode)
{
	zcl_lightColorCtrlAttr_t *pColor = zcl_colorAttrGet();

	if (!preserveMode)
	{
		sampleLight_updateColorMode(ZCL_COLOR_MODE_CURRENT_HUE_SATURATION);
		pColor->colorMode = ZCL_COLOR_MODE_CURRENT_HUE_SATURATION;
		pColor->enhancedColorMode = ZCL_COLOR_MODE_CURRENT_HUE_SATURATION;
	}

	colorInfo.currentSaturation256 = (u16)(pColor->currentSaturation) << 8;

	colorInfo.saturationRemainingTime = (cmd->transitionTime == 0) ? 1 : INTERP_STEPS_FROM_ONE_TENTH(cmd->transitionTime, ZCL_COLOR_CHANGE_INTERVAL);

	colorInfo.stepSaturation256 = ((s32)(cmd->saturation - pColor->currentSaturation)) << 8;
	colorInfo.stepSaturation256 /= (s32)colorInfo.saturationRemainingTime;

	light_applyUpdate(&pColor->currentSaturation, &colorInfo.currentSaturation256, &colorInfo.stepSaturation256, &colorInfo.saturationRemainingTime,
					  ZCL_COLOR_ATTR_SATURATION_MIN, ZCL_COLOR_ATTR_SATURATION_MAX, FALSE);

	sampleLight_colorTimerStop();
	if (colorInfo.saturationRemainingTime)
	{
		colorTimerEvt = TL_ZB_TIMER_SCHEDULE(sampleLight_colorTimerEvtCb, NULL, ZCL_COLOR_CHANGE_INTERVAL);
	}
}

/*********************************************************************
 * @fn      sampleLight_moveSaturationProcess
 *
 * @brief
 *
 * @param   cmd
 *
 * @return  None
 */
static void sampleLight_moveSaturationProcess(zcl_colorCtrlMoveSaturationCmd_t *cmd)
{
	zcl_lightColorCtrlAttr_t *pColor = zcl_colorAttrGet();

	sampleLight_updateColorMode(ZCL_COLOR_MODE_CURRENT_HUE_SATURATION);

	pColor->colorMode = ZCL_COLOR_MODE_CURRENT_HUE_SATURATION;
	pColor->enhancedColorMode = ZCL_COLOR_MODE_CURRENT_HUE_SATURATION;

	colorInfo.currentSaturation256 = (u16)(pColor->currentSaturation) << 8;

	switch (cmd->moveMode)
	{
	case COLOR_CTRL_MOVE_STOP:
		colorInfo.stepSaturation256 = 0;
		colorInfo.saturationRemainingTime = 0;
		break;
	case COLOR_CTRL_MOVE_UP:
		colorInfo.stepSaturation256 = (((s32)cmd->rate) << 8) / 10;
		colorInfo.saturationRemainingTime = 0xFFFF;
		break;
	case COLOR_CTRL_MOVE_DOWN:
		colorInfo.stepSaturation256 = ((-(s32)cmd->rate) << 8) / 10;
		colorInfo.saturationRemainingTime = 0xFFFF;
		break;
	default:
		break;
	}

	light_applyUpdate(&pColor->currentSaturation, &colorInfo.currentSaturation256, &colorInfo.stepSaturation256, &colorInfo.saturationRemainingTime,
					  ZCL_COLOR_ATTR_SATURATION_MIN, ZCL_COLOR_ATTR_SATURATION_MAX, FALSE);

	sampleLight_colorTimerStop();
	if (colorInfo.saturationRemainingTime)
	{
		colorTimerEvt = TL_ZB_TIMER_SCHEDULE(sampleLight_colorTimerEvtCb, NULL, ZCL_COLOR_CHANGE_INTERVAL);
	}
}

/*********************************************************************
 * @fn      sampleLight_stepSaturationProcess
 *
 * @brief
 *
 * @param   cmd
 *
 * @return  None
 */
static void sampleLight_stepSaturationProcess(zcl_colorCtrlStepSaturationCmd_t *cmd)
{
	zcl_lightColorCtrlAttr_t *pColor = zcl_colorAttrGet();

	sampleLight_updateColorMode(ZCL_COLOR_MODE_CURRENT_HUE_SATURATION);

	pColor->colorMode = ZCL_COLOR_MODE_CURRENT_HUE_SATURATION;
	pColor->enhancedColorMode = ZCL_COLOR_MODE_CURRENT_HUE_SATURATION;

	colorInfo.currentSaturation256 = (u16)(pColor->currentSaturation) << 8;

	colorInfo.saturationRemainingTime = (cmd->transitionTime == 0) ? 1 : INTERP_STEPS_FROM_ONE_TENTH(cmd->transitionTime, ZCL_COLOR_CHANGE_INTERVAL);

	colorInfo.stepSaturation256 = (((s32)cmd->stepSize) << 8) / colorInfo.saturationRemainingTime;

	switch (cmd->stepMode)
	{
	case COLOR_CTRL_STEP_MODE_UP:
		break;
	case COLOR_CTRL_STEP_MODE_DOWN:
		colorInfo.stepSaturation256 = -colorInfo.stepSaturation256;
		break;
	default:
		break;
	}

	light_applyUpdate(&pColor->currentSaturation, &colorInfo.currentSaturation256, &colorInfo.stepSaturation256, &colorInfo.saturationRemainingTime,
					  ZCL_COLOR_ATTR_SATURATION_MIN, ZCL_COLOR_ATTR_SATURATION_MAX, FALSE);

	sampleLight_colorTimerStop();
	if (colorInfo.saturationRemainingTime)
	{
		colorTimerEvt = TL_ZB_TIMER_SCHEDULE(sampleLight_colorTimerEvtCb, NULL, ZCL_COLOR_CHANGE_INTERVAL);
	}
}

/*********************************************************************
 * @fn      sampleLight_moveToHueAndSaturationProcess
 *
 * @brief
 *
 * @param   cmd
 *
 * @return  None
 */
static void sampleLight_moveToHueAndSaturationProcess(zcl_colorCtrlMoveToHueAndSaturationCmd_t *cmd)
{
	zcl_colorCtrlMoveToHueCmd_t moveToHueCmd;
	zcl_colorCtrlMoveToSaturationCmd_t moveToSaturationCmd;

	moveToHueCmd.hue = cmd->hue;
	moveToHueCmd.direction = COLOR_CTRL_DIRECTION_SHORTEST_DISTANCE;
	moveToHueCmd.transitionTime = cmd->transitionTime;

	moveToSaturationCmd.saturation = cmd->saturation;
	moveToSaturationCmd.transitionTime = cmd->transitionTime;

	sampleLight_moveToHueProcess(&moveToHueCmd);
	sampleLight_moveToSaturationProcess(&moveToSaturationCmd, false);
}


/***
 * 
 * HEAVY TODO BELOW this is entirely unimplemented and causing issues if XY support is indicated!
 * /

/*
 * @fn      sampleLight_moveToColorProcess
 *
 * @brief
 *
 * @param   cmd
 *
 * @return  None
 */
static void sampleLight_moveToColorProcess(zcl_colorCtrlMoveToColorCmd_t *cmd)
{
	zcl_lightColorCtrlAttr_t *pColor = zcl_colorAttrGet();

	sampleLight_updateColorMode(ZCL_COLOR_MODE_CURRENT_X_Y);

	pColor->colorMode = ZCL_COLOR_MODE_CURRENT_X_Y;
	pColor->enhancedColorMode = ZCL_COLOR_MODE_CURRENT_X_Y;

	pColor->currentX = cmd->colorX;
	pColor->currentY = cmd->colorY;
	sampleLight_colorTimerStop();
	light_fresh();
}

/*********************************************************************
 * @fn      sampleLight_moveColorProcess
 *
 * @brief
 *
 * @param   cmd
 *
 * @return  None
 */
static void sampleLight_moveColorProcess(zcl_colorCtrlMoveColorCmd_t *cmd)
{
	/*
	zcl_lightColorCtrlAttr_t *pColor = zcl_colorAttrGet();

	sampleLight_updateColorMode(ZCL_COLOR_MODE_CURRENT_X_Y);

	pColor->colorMode = ZCL_COLOR_MODE_CURRENT_X_Y;
	pColor->enhancedColorMode = ZCL_COLOR_MODE_CURRENT_X_Y;
	*/
}

/*********************************************************************
 * @fn      sampleLight_stepColorProcess
 *
 * @brief
 *
 * @param   cmd
 *
 * @return  None
 */
static void sampleLight_stepColorProcess(zcl_colorCtrlStepColorCmd_t *cmd)
{
	/*
	zcl_lightColorCtrlAttr_t *pColor = zcl_colorAttrGet();

	sampleLight_updateColorMode(ZCL_COLOR_MODE_CURRENT_X_Y);

	pColor->colorMode = ZCL_COLOR_MODE_CURRENT_X_Y;
	pColor->enhancedColorMode = ZCL_COLOR_MODE_CURRENT_X_Y;
	*/
}

/*********************************************************************
 * @fn      sampleLight_enhancedMoveToHueProcess
 *
 * @brief
 *
 * @param   cmd
 *
 * @return  None
 */
static void sampleLight_enhancedMoveToHueProcess(zcl_colorCtrlEnhancedMoveToHueCmd_t *cmd)
{
	zcl_lightColorCtrlAttr_t *pColor = zcl_colorAttrGet();

	sampleLight_updateColorMode(ZCL_COLOR_MODE_CURRENT_HUE_SATURATION);

	pColor->colorMode = ZCL_COLOR_MODE_CURRENT_HUE_SATURATION;
	pColor->enhancedColorMode = ZCL_ENHANCED_COLOR_MODE_CURRENT_HUE_SATURATION;

	colorInfo.currentEnhancedHue256 = (u32)(pColor->enhancedCurrentHue) << 8;
	s32 hueDiff = (s32)cmd->enhancedHue - pColor->enhancedCurrentHue;

	switch (cmd->direction)
	{
	case COLOR_CTRL_DIRECTION_SHORTEST_DISTANCE:
		if (hueDiff > (ZCL_COLOR_ATTR_ENHANCED_HUE_MAX / 2))
		{
			hueDiff -= (ZCL_COLOR_ATTR_ENHANCED_HUE_MAX + 1);
		}
		else if (hueDiff < -ZCL_COLOR_ATTR_ENHANCED_HUE_MAX / 2)
		{
			hueDiff += (ZCL_COLOR_ATTR_ENHANCED_HUE_MAX + 1);
		}
		break;
	case COLOR_CTRL_DIRECTION_LONGEST_DISTANCE:
		if ((hueDiff > 0) && (hueDiff < (ZCL_COLOR_ATTR_ENHANCED_HUE_MAX / 2)))
		{
			hueDiff -= (ZCL_COLOR_ATTR_ENHANCED_HUE_MAX + 1);
		}
		else if ((hueDiff < 0) && (hueDiff > -ZCL_COLOR_ATTR_ENHANCED_HUE_MAX / 2))
		{
			hueDiff += (ZCL_COLOR_ATTR_ENHANCED_HUE_MAX + 1);
		}
		break;
	case COLOR_CTRL_DIRECTION_UP:
		if (hueDiff < 0)
		{
			hueDiff += ZCL_COLOR_ATTR_ENHANCED_HUE_MAX;
		}
		break;
	case COLOR_CTRL_DIRECTION_DOWN:
		if (hueDiff > 0)
		{
			hueDiff -= ZCL_COLOR_ATTR_ENHANCED_HUE_MAX;
		}
		break;
	default:
		break;
	}

	colorInfo.enhancedHueRemainingTime = (cmd->transitionTime == 0) ? 1 : INTERP_STEPS_FROM_ONE_TENTH(cmd->transitionTime, ZCL_COLOR_CHANGE_INTERVAL);
	colorInfo.stepEnhancedHue256 = ((s32)hueDiff) << 8;
	colorInfo.stepEnhancedHue256 /= (s32)colorInfo.enhancedHueRemainingTime;

	light_applyUpdate_16(&pColor->enhancedCurrentHue, &colorInfo.currentEnhancedHue256, &colorInfo.stepEnhancedHue256, &colorInfo.enhancedHueRemainingTime,
					  ZCL_COLOR_ATTR_ENHANCED_HUE_MIN, ZCL_COLOR_ATTR_ENHANCED_HUE_MAX, TRUE);
	
	sampleLight_colorTimerStop();
	if (colorInfo.enhancedHueRemainingTime)
	{
		colorTimerEvt = TL_ZB_TIMER_SCHEDULE(sampleLight_colorTimerEvtCb, NULL, ZCL_COLOR_CHANGE_INTERVAL);
	}
}

/*********************************************************************
 * @fn      sampleLight_enhancedMoveHueProcess
 *
 * @brief
 *
 * @param   cmd
 *
 * @return  None
 */
static void sampleLight_enhancedMoveHueProcess(zcl_colorCtrlEnhancedMoveHueCmd_t *cmd)
{
	zcl_lightColorCtrlAttr_t *pColor = zcl_colorAttrGet();

	sampleLight_updateColorMode(ZCL_COLOR_MODE_CURRENT_HUE_SATURATION);

	pColor->colorMode = ZCL_COLOR_MODE_CURRENT_HUE_SATURATION;
	pColor->enhancedColorMode = ZCL_ENHANCED_COLOR_MODE_CURRENT_HUE_SATURATION;

	switch (cmd->moveMode)
	{
	case COLOR_CTRL_MOVE_STOP:
		break;
	case COLOR_CTRL_MOVE_UP:
		break;
	case COLOR_CTRL_MOVE_DOWN:
		break;
	default:
		break;
	}
}

/*********************************************************************
 * @fn      sampleLight_enhancedStepHueProcess
 *
 * @brief
 *
 * @param   cmd
 *
 * @return  None
 */
static void sampleLight_enhancedStepHueProcess(zcl_colorCtrlEnhancedStepHueCmd_t *cmd)
{
	zcl_lightColorCtrlAttr_t *pColor = zcl_colorAttrGet();

	sampleLight_updateColorMode(ZCL_COLOR_MODE_CURRENT_HUE_SATURATION);

	pColor->colorMode = ZCL_COLOR_MODE_CURRENT_HUE_SATURATION;
	pColor->enhancedColorMode = ZCL_ENHANCED_COLOR_MODE_CURRENT_HUE_SATURATION;

	switch (cmd->stepMode)
	{
	case COLOR_CTRL_STEP_MODE_UP:
		break;
	case COLOR_CTRL_STEP_MODE_DOWN:
		break;
	default:
		break;
	}
}

/*********************************************************************
 * @fn      sampleLight_enhancedMoveToHueAndSaturationProcess
 *
 * @brief
 *
 * @param   cmd
 *
 * @return  None
 */
static void sampleLight_enhancedMoveToHueAndSaturationProcess(zcl_colorCtrlEnhancedMoveToHueAndSaturationCmd_t *cmd)
{
	zcl_colorCtrlEnhancedMoveToHueCmd_t enhancedMoveToHueCmd;
	zcl_colorCtrlMoveToSaturationCmd_t moveToSaturationCmd;

	enhancedMoveToHueCmd.enhancedHue = cmd->enhancedHue;
	enhancedMoveToHueCmd.direction = COLOR_CTRL_DIRECTION_SHORTEST_DISTANCE;
	enhancedMoveToHueCmd.transitionTime = cmd->transitionTime;

	moveToSaturationCmd.saturation = cmd->saturation;
	moveToSaturationCmd.transitionTime = cmd->transitionTime;

	sampleLight_moveToSaturationProcess(&moveToSaturationCmd, true);
	sampleLight_enhancedMoveToHueProcess(&enhancedMoveToHueCmd);
}

/*********************************************************************
 * @fn      sampleLight_colorLoopSetProcess
 *
 * @brief
 *
 * @param   cmd
 *
 * @return  None
 */
static void sampleLight_colorLoopSetProcess(zcl_colorCtrlColorLoopSetCmd_t *cmd)
{
	zcl_lightColorCtrlAttr_t *pColor = zcl_colorAttrGet();

	if (cmd->updateFlags.bits.direction)
	{
		pColor->colorLoopDirection = cmd->direction;
	}

	if (cmd->updateFlags.bits.time)
	{
		pColor->colorLoopTime = cmd->time;
	}

	if (cmd->updateFlags.bits.startHue)
	{
		pColor->colorLoopStartEnhancedHue = cmd->startHue;
	}

	if (cmd->updateFlags.bits.action)
	{
		switch (cmd->action)
		{
		case COLOR_LOOP_SET_DEACTION:
			pColor->colorLoopActive = 0;
			sampleLight_colorLoopTimerStop();
			pColor->enhancedCurrentHue = pColor->colorLoopStoredEnhancedHue;
			pColor->currentHue = (u8)(pColor->enhancedCurrentHue >> 8);
			pColor->colorMode = ZCL_COLOR_MODE_CURRENT_HUE_SATURATION;
			pColor->enhancedColorMode = ZCL_ENHANCED_COLOR_MODE_CURRENT_HUE_SATURATION;
			sampleLight_updateColor();
			break;
		case COLOR_LOOP_SET_ACTION_FROM_COLOR_LOOP_START_ENHANCED_HUE:
			pColor->colorLoopStoredEnhancedHue = pColor->enhancedCurrentHue;
			pColor->enhancedCurrentHue = pColor->colorLoopStartEnhancedHue;
			pColor->currentHue = (u8)(pColor->enhancedCurrentHue >> 8);
			goto color_loop_start;
		case COLOR_LOOP_SET_ACTION_FROM_ENHANCED_CURRENT_HUE:
			pColor->colorLoopStoredEnhancedHue = pColor->enhancedCurrentHue;
		color_loop_start:
			if (pColor->colorLoopTime == 0)
			{
				pColor->colorLoopTime = 25;
			}
			if (pColor->currentSaturation == 0)
			{
				pColor->currentSaturation = 254;
			}
			pColor->colorMode = ZCL_COLOR_MODE_CURRENT_HUE_SATURATION;
			pColor->enhancedColorMode = ZCL_ENHANCED_COLOR_MODE_CURRENT_HUE_SATURATION;
			pColor->colorLoopActive = 1;
			sampleLight_colorLoopTimerStop();
			colorLoopTimerEvt = TL_ZB_TIMER_SCHEDULE(sampleLight_colorLoopTimerEvtCb, NULL, ZCL_COLOR_CHANGE_INTERVAL);
			sampleLight_updateColor();
			break;
		default:
			break;
		}
	}
}

/*********************************************************************
 * @fn      sampleLight_moveToColorTemperatureProcess
 *
 * @brief
 *
 * @param   cmd
 *
 * @return  None
 */
static void sampleLight_moveToColorTemperatureProcess(zcl_colorCtrlMoveToColorTemperatureCmd_t *cmd)
{
	zcl_lightColorCtrlAttr_t *pColor = zcl_colorAttrGet();

	sampleLight_updateColorMode(ZCL_COLOR_MODE_COLOR_TEMPERATURE_MIREDS);

	pColor->colorMode = ZCL_COLOR_MODE_COLOR_TEMPERATURE_MIREDS;
	pColor->enhancedColorMode = ZCL_COLOR_MODE_COLOR_TEMPERATURE_MIREDS;

	colorInfo.colorTempMinMireds = pColor->colorTempPhysicalMinMireds;
	colorInfo.colorTempMaxMireds = pColor->colorTempPhysicalMaxMireds;

	colorInfo.currentColorTemp256 = (u32)(pColor->colorTemperatureMireds) << 8;

	colorInfo.colorTempRemainingTime = (cmd->transitionTime == 0) ? 1 : INTERP_STEPS_FROM_ONE_TENTH(cmd->transitionTime, ZCL_COLOR_CHANGE_INTERVAL);

	colorInfo.stepColorTemp256 = ((s32)(cmd->colorTemperature - pColor->colorTemperatureMireds)) << 8;
	colorInfo.stepColorTemp256 /= (s32)colorInfo.colorTempRemainingTime;

	light_applyUpdate_16(&pColor->colorTemperatureMireds, &colorInfo.currentColorTemp256, &colorInfo.stepColorTemp256, &colorInfo.colorTempRemainingTime,
						 colorInfo.colorTempMinMireds, colorInfo.colorTempMaxMireds, FALSE);

	sampleLight_colorTimerStop();
	if (colorInfo.colorTempRemainingTime)
	{
		colorTimerEvt = TL_ZB_TIMER_SCHEDULE(sampleLight_colorTimerEvtCb, NULL, ZCL_COLOR_CHANGE_INTERVAL);
	}
}

/*********************************************************************
 * @fn      sampleLight_moveColorTemperatureProcess
 *
 * @brief
 *
 * @param   cmd
 *
 * @return  None
 */
static void sampleLight_moveColorTemperatureProcess(zcl_colorCtrlMoveColorTemperatureCmd_t *cmd)
{
	zcl_lightColorCtrlAttr_t *pColor = zcl_colorAttrGet();

	sampleLight_updateColorMode(ZCL_COLOR_MODE_COLOR_TEMPERATURE_MIREDS);

	pColor->colorMode = ZCL_COLOR_MODE_COLOR_TEMPERATURE_MIREDS;
	pColor->enhancedColorMode = ZCL_COLOR_MODE_COLOR_TEMPERATURE_MIREDS;

	if (cmd->colorTempMinMireds)
	{
		colorInfo.colorTempMinMireds = (cmd->colorTempMinMireds < pColor->colorTempPhysicalMinMireds) ? pColor->colorTempPhysicalMinMireds
																									  : cmd->colorTempMinMireds;
	}
	else
	{
		colorInfo.colorTempMinMireds = pColor->colorTempPhysicalMinMireds;
	}

	if (cmd->colorTempMaxMireds)
	{
		colorInfo.colorTempMaxMireds = (cmd->colorTempMaxMireds > pColor->colorTempPhysicalMaxMireds) ? pColor->colorTempPhysicalMaxMireds
																									  : cmd->colorTempMaxMireds;
	}
	else
	{
		colorInfo.colorTempMaxMireds = pColor->colorTempPhysicalMaxMireds;
	}

	colorInfo.currentColorTemp256 = (u32)(pColor->colorTemperatureMireds) << 8;

	switch (cmd->moveMode)
	{
	case COLOR_CTRL_MOVE_STOP:
		colorInfo.stepColorTemp256 = 0;
		colorInfo.colorTempRemainingTime = 0;
		break;
	case COLOR_CTRL_MOVE_UP:
		colorInfo.stepColorTemp256 = (((s32)cmd->rate) << 8) / 10;
		colorInfo.colorTempRemainingTime = 0xFFFF;
		break;
	case COLOR_CTRL_MOVE_DOWN:
		colorInfo.stepColorTemp256 = ((-(s32)cmd->rate) << 8) / 10;
		colorInfo.colorTempRemainingTime = 0xFFFF;
		break;
	default:
		break;
	}

	light_applyUpdate_16(&pColor->colorTemperatureMireds, &colorInfo.currentColorTemp256, &colorInfo.stepColorTemp256, &colorInfo.colorTempRemainingTime,
						 colorInfo.colorTempMinMireds, colorInfo.colorTempMaxMireds, FALSE);

	sampleLight_colorTimerStop();
	if (colorInfo.colorTempRemainingTime)
	{
		colorTimerEvt = TL_ZB_TIMER_SCHEDULE(sampleLight_colorTimerEvtCb, NULL, ZCL_COLOR_CHANGE_INTERVAL);
	}
}

/*********************************************************************
 * @fn      sampleLight_stepColorTemperatureProcess
 *
 * @brief
 *
 * @param   cmd
 *
 * @return  None
 */
static void sampleLight_stepColorTemperatureProcess(zcl_colorCtrlStepColorTemperatureCmd_t *cmd)
{
	zcl_lightColorCtrlAttr_t *pColor = zcl_colorAttrGet();

	sampleLight_updateColorMode(ZCL_COLOR_MODE_COLOR_TEMPERATURE_MIREDS);

	pColor->colorMode = ZCL_COLOR_MODE_COLOR_TEMPERATURE_MIREDS;
	pColor->enhancedColorMode = ZCL_COLOR_MODE_COLOR_TEMPERATURE_MIREDS;

	if (cmd->colorTempMinMireds)
	{
		colorInfo.colorTempMinMireds = (cmd->colorTempMinMireds < pColor->colorTempPhysicalMinMireds) ? pColor->colorTempPhysicalMinMireds
																									  : cmd->colorTempMinMireds;
	}
	else
	{
		colorInfo.colorTempMinMireds = pColor->colorTempPhysicalMinMireds;
	}

	if (cmd->colorTempMaxMireds)
	{
		colorInfo.colorTempMaxMireds = (cmd->colorTempMaxMireds > pColor->colorTempPhysicalMaxMireds) ? pColor->colorTempPhysicalMaxMireds
																									  : cmd->colorTempMaxMireds;
	}
	else
	{
		colorInfo.colorTempMaxMireds = pColor->colorTempPhysicalMaxMireds;
	}

	colorInfo.currentColorTemp256 = (u32)(pColor->colorTemperatureMireds) << 8;

	colorInfo.colorTempRemainingTime = (cmd->transitionTime == 0) ? 1 : INTERP_STEPS_FROM_ONE_TENTH(cmd->transitionTime, ZCL_COLOR_CHANGE_INTERVAL);

	colorInfo.stepColorTemp256 = (((s32)cmd->stepSize) << 8) / colorInfo.colorTempRemainingTime;

	switch (cmd->stepMode)
	{
	case COLOR_CTRL_STEP_MODE_UP:
		break;
	case COLOR_CTRL_STEP_MODE_DOWN:
		colorInfo.stepColorTemp256 = -colorInfo.stepColorTemp256;
		break;
	default:
		break;
	}

	light_applyUpdate_16(&pColor->colorTemperatureMireds, &colorInfo.currentColorTemp256, &colorInfo.stepColorTemp256, &colorInfo.colorTempRemainingTime,
						 colorInfo.colorTempMinMireds, colorInfo.colorTempMaxMireds, FALSE);
	
	sampleLight_colorTimerStop();
	if (colorInfo.colorTempRemainingTime)
	{
		colorTimerEvt = TL_ZB_TIMER_SCHEDULE(sampleLight_colorTimerEvtCb, NULL, ZCL_COLOR_CHANGE_INTERVAL);
	}
}

/*********************************************************************
 * @fn      sampleLight_stopMoveStepProcess
 *
 * @brief
 *
 * @param   cmd
 *
 * @return  None
 */
static void sampleLight_stopMoveStepProcess(void)
{
	// zcl_lightColorCtrlAttr_t *pColor = zcl_colorAttrGet();

	colorInfo.hueRemainingTime = 0;
	colorInfo.saturationRemainingTime = 0;
	colorInfo.colorTempRemainingTime = 0;

	sampleLight_colorTimerStop();
}

/*********************************************************************
 * @fn      sampleLight_colorCtrlCb
 *
 * @brief   Handler for ZCL COLOR CONTROL command. This function will set Color Control attribute first.
 *
 * @param   pAddrInfo
 * @param   cmdId - color cluster command id
 * @param   cmdPayload
 *
 * @return  status_t
 */
status_t sampleLight_colorCtrlCb(zclIncomingAddrInfo_t *pAddrInfo, u8 cmdId, void *cmdPayload)
{
	if (pAddrInfo->dstEp == SAMPLE_LIGHT_ENDPOINT)
	{
		/* In external/music mode normal colour commands are expected and must not cancel the mode. */
		if (!(effectMode == EFFECT_MODE_MUSIC && cmdId != ZCL_CMD_LIGHT_COLOR_CONTROL_COLOR_LOOP_SET))
		{
			effect_cancel_for_command();
		}

		switch (cmdId)
		{
		case ZCL_CMD_LIGHT_COLOR_CONTROL_MOVE_TO_HUE:
			sampleLight_moveToHueProcess((zcl_colorCtrlMoveToHueCmd_t *)cmdPayload);
			break;
		case ZCL_CMD_LIGHT_COLOR_CONTROL_MOVE_HUE:
			sampleLight_moveHueProcess((zcl_colorCtrlMoveHueCmd_t *)cmdPayload);
			break;
		case ZCL_CMD_LIGHT_COLOR_CONTROL_STEP_HUE:
			sampleLight_stepHueProcess((zcl_colorCtrlStepHueCmd_t *)cmdPayload);
			break;
		case ZCL_CMD_LIGHT_COLOR_CONTROL_MOVE_TO_SATURATION:
			sampleLight_moveToSaturationProcess((zcl_colorCtrlMoveToSaturationCmd_t *)cmdPayload, false);
			break;
		case ZCL_CMD_LIGHT_COLOR_CONTROL_MOVE_SATURATION:
			sampleLight_moveSaturationProcess((zcl_colorCtrlMoveSaturationCmd_t *)cmdPayload);
			break;
		case ZCL_CMD_LIGHT_COLOR_CONTROL_STEP_SATURATION:
			sampleLight_stepSaturationProcess((zcl_colorCtrlStepSaturationCmd_t *)cmdPayload);
			break;
		case ZCL_CMD_LIGHT_COLOR_CONTROL_MOVE_TO_HUE_AND_SATURATION:
			sampleLight_moveToHueAndSaturationProcess((zcl_colorCtrlMoveToHueAndSaturationCmd_t *)cmdPayload);
			break;
		case ZCL_CMD_LIGHT_COLOR_CONTROL_MOVE_TO_COLOR:
			sampleLight_moveToColorProcess((zcl_colorCtrlMoveToColorCmd_t *)cmdPayload);
			break;
		case ZCL_CMD_LIGHT_COLOR_CONTROL_MOVE_COLOR:
			sampleLight_moveColorProcess((zcl_colorCtrlMoveColorCmd_t *)cmdPayload);
			break;
		case ZCL_CMD_LIGHT_COLOR_CONTROL_STEP_COLOR:
			sampleLight_stepColorProcess((zcl_colorCtrlStepColorCmd_t *)cmdPayload);
			break;
		case ZCL_CMD_LIGHT_COLOR_CONTROL_ENHANCED_MOVE_TO_HUE:
			sampleLight_enhancedMoveToHueProcess((zcl_colorCtrlEnhancedMoveToHueCmd_t *)cmdPayload);
			break;
		case ZCL_CMD_LIGHT_COLOR_CONTROL_ENHANCED_MOVE_HUE:
			sampleLight_enhancedMoveHueProcess((zcl_colorCtrlEnhancedMoveHueCmd_t *)cmdPayload);
			break;
		case ZCL_CMD_LIGHT_COLOR_CONTROL_ENHANCED_STEP_HUE:
			sampleLight_enhancedStepHueProcess((zcl_colorCtrlEnhancedStepHueCmd_t *)cmdPayload);
			break;
		case ZCL_CMD_LIGHT_COLOR_CONTROL_ENHANCED_MOVE_TO_HUE_AND_SATURATION:
			sampleLight_enhancedMoveToHueAndSaturationProcess((zcl_colorCtrlEnhancedMoveToHueAndSaturationCmd_t *)cmdPayload);
			break;
		case ZCL_CMD_LIGHT_COLOR_CONTROL_COLOR_LOOP_SET:
			sampleLight_colorLoopSetProcess((zcl_colorCtrlColorLoopSetCmd_t *)cmdPayload);
			break;
		case ZCL_CMD_LIGHT_COLOR_CONTROL_MOVE_TO_COLOR_TEMPERATURE:
			sampleLight_moveToColorTemperatureProcess((zcl_colorCtrlMoveToColorTemperatureCmd_t *)cmdPayload);
			break;
		case ZCL_CMD_LIGHT_COLOR_CONTROL_MOVE_COLOR_TEMPERATURE:
			sampleLight_moveColorTemperatureProcess((zcl_colorCtrlMoveColorTemperatureCmd_t *)cmdPayload);
			break;
		case ZCL_CMD_LIGHT_COLOR_CONTROL_STEP_COLOR_TEMPERATURE:
			sampleLight_stepColorTemperatureProcess((zcl_colorCtrlStepColorTemperatureCmd_t *)cmdPayload);
			break;
		case ZCL_CMD_LIGHT_COLOR_CONTROL_STOP_MOVE_STEP:
			sampleLight_stopMoveStepProcess();
			break;
		default:
			break;
		}
	}

	return ZCL_STA_SUCCESS;
}

#endif /* ZCL_LIGHT_COLOR_CONTROL */

#endif /* __PROJECT_TL_DIMMABLE_LIGHT__ */
