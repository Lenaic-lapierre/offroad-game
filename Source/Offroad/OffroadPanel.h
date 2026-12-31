#pragma once

#include "CoreMinimal.h"
#include "OffroadSim/SoundLevels.h"
#include "Widgets/SCompoundWidget.h"

class AOffroadSave;
class AOffroadSoundscape;
class UOffroadSession;
class SEditableTextBox;
class SSlider;

// Le panneau de reglages, a droite de l'ecran. On peut conduire pendant qu'on regle :
// seul le champ d'adresse prend le clavier, le temps d'y ecrire.
DECLARE_DELEGATE_OneParam(FOnPlaceChosen, int32);
DECLARE_DELEGATE_OneParam(FOnHourChosen, double);

class SOffroadPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SOffroadPanel) {}
		SLATE_ARGUMENT(TWeakObjectPtr<AOffroadSoundscape>, Sound)
		SLATE_ARGUMENT(TWeakObjectPtr<UOffroadSession>, Session)
		SLATE_ARGUMENT(TWeakObjectPtr<AOffroadSave>, Save)
		SLATE_EVENT(FSimpleDelegate, OnFly)
		SLATE_ATTRIBUTE(FText, FlyLabel)
		SLATE_EVENT(FSimpleDelegate, OnRain)
		SLATE_EVENT(FSimpleDelegate, OnGarage)
		SLATE_EVENT(FOnPlaceChosen, OnPlace)
		SLATE_EVENT(FSimpleDelegate, OnClose)
		SLATE_ATTRIBUTE(FText, RainLabel)
		SLATE_ATTRIBUTE(double, Hour)
		SLATE_ATTRIBUTE(double, Pace)
		SLATE_EVENT(FOnHourChosen, OnHour)
		SLATE_EVENT(FOnHourChosen, OnPace)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	static constexpr float PanelWidth = 470.0f;   // sur un ecran de 1080 lignes
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	// Pendant qu'on ecrit une adresse, les lettres ne sont plus des touches du jeu.
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& KeyEvent) override { return FReply::Handled(); }

	// Milieu du curseur : volume d'origine. L'oreille entend des rapports, pas des ecarts.
	static float GainAt(float Position) { return FMath::Square(2.0f * Position); }
	static float PositionOf(float Gain) { return 0.5f * FMath::Sqrt(FMath::Max(0.0f, Gain)); }

	TSharedPtr<SEditableTextBox> GetAddressBox() const { return Address; }
	TSharedPtr<SSlider> SliderOf(offroad::Fader Which) const { return Sliders[static_cast<int32>(Which)]; }
	TSharedPtr<SSlider> GetHourSlider() const { return HourSlider; }
	TSharedPtr<SSlider> GetSteeringSlider() const { return SteeringSlider; }

private:
	TSharedRef<SWidget> MakeRow(offroad::Fader Which);
	static TSharedRef<SWidget> MakeComfort(const TCHAR* Name, float (*Get)(), void (*Set)(float), float Most, TSharedPtr<SSlider>* Out = nullptr);
	TSharedRef<SWidget> MakeHour(const FArguments& InArgs);
	TSharedRef<SWidget> MakeButton(const TAttribute<FText>& Label, const FSimpleDelegate& Action);

	TSharedRef<SWidget> MakeTogether();
	TSharedRef<SWidget> MakeSave(const TWeakObjectPtr<AOffroadSave>& Save);
	double SureUntil = -1.0;   // recommencer demande deux clics
	void JoinTyped();

	TWeakObjectPtr<AOffroadSoundscape> Sound;
	TWeakObjectPtr<UOffroadSession> Session;
	TSharedPtr<SEditableTextBox> Address;
	TSharedPtr<SSlider> Sliders[offroad::FaderCount], HourSlider, SteeringSlider;
};
