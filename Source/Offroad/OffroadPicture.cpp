#include "OffroadPicture.h"

#include "Engine/Scene.h"
#include "OffroadStyle.h"

void OffroadPicture::Prepare(FPostProcessSettings& Look)
{
	Look.bOverride_AutoExposureMinBrightness = true;
	Look.bOverride_AutoExposureBias = Look.bOverride_VignetteIntensity = Look.bOverride_ColorSaturation = true;
	Look.AutoExposureBias = -0.45f;
	Look.VignetteIntensity = 0.2f;
	if (OffroadStyle::IsReal())
	{
		Look.bOverride_WhiteTemp = Look.bOverride_ColorContrast = Look.bOverride_ColorGainShadows = Look.bOverride_ColorGainHighlights = Look.bOverride_ColorSaturationShadows = true;
		Look.bOverride_FilmSlope = Look.bOverride_FilmToe = Look.bOverride_BloomIntensity = Look.bOverride_Sharpen = true;
		Look.bOverride_LocalExposureHighlightContrastScale = Look.bOverride_LocalExposureShadowContrastScale = Look.bOverride_LocalExposureDetailStrength = true;
		Look.VignetteIntensity = 0.38f;
		// Les tons : une courbe un peu plus franche que celle d'Unreal, sans boucher les noirs.
		Look.FilmSlope = 0.90f;
		Look.FilmToe = 0.57f;
		Look.BloomIntensity = 0.55f;
		Look.Sharpen = 0.45f;
		// Comme deux reglages d'un logiciel photo : on retient le ciel, on ouvre les ombres, on releve la matiere.
		Look.LocalExposureHighlightContrastScale = 0.72f;
		Look.LocalExposureShadowContrastScale = 0.80f;
		Look.LocalExposureDetailStrength = 1.20f;
	}
	Set(Look, 0.0, 0.0);
}

void OffroadPicture::Set(FPostProcessSettings& Look, double Gloom, double Night)
{
	const double Fair = 1.0 - Gloom;
	if (!OffroadStyle::IsReal()) { Look.ColorSaturation = FVector4(1.0, 1.0, 1.0, FMath::Lerp(1.12, 0.82, Gloom)); return; }
	Look.ColorSaturation = FVector4(1.0, 1.0, 1.0, FMath::Lerp(1.08, 0.82, Gloom) - 0.16 * Night);   // la nuit, l'oeil voit moins les couleurs
	Look.ColorContrast = FVector4(1.0, 1.0, 1.0, FMath::Lerp(1.07, 1.02, Gloom));
	Look.WhiteTemp = static_cast<float>(FMath::Lerp(6650.0, 6500.0, Gloom));
	Look.ColorSaturationShadows = FVector4(1.0, 1.0, 1.0, 0.92);
	Look.ColorGainShadows = FVector4(1.0 - 0.06 * Fair, 1.0 - 0.01 * Fair, 1.0 + 0.09 * Fair, 1.0);
	Look.ColorGainHighlights = FVector4(1.0 + 0.035 * Fair, 1.0 + 0.005 * Fair, 1.0 - 0.045 * Fair, 1.0);
}
