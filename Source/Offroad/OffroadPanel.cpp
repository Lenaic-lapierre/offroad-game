#include "OffroadPanel.h"

#include "Framework/Application/SlateApplication.h"
#include "OffroadSession.h"
#include "OffroadComfort.h"
#include "OffroadMap.h"
#include "OffroadSave.h"
#include "OffroadShapes.h"
#include "OffroadSoundscape.h"
#include "OffroadTerrain.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SUniformGridPanel.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

using namespace offroad;

namespace
{
	const FLinearColor Back(0.015f, 0.018f, 0.016f, 0.90f);
	const FLinearColor Ink(0.92f, 0.90f, 0.82f);
	const FLinearColor Dim(0.55f, 0.55f, 0.50f);
	const FLinearColor Warm(1.00f, 0.62f, 0.18f);

	TSharedRef<STextBlock> Words(const TAttribute<FText>& Text, int32 Size, const TAttribute<FSlateColor>& Color)
	{
		return SNew(STextBlock).Text(Text).Font(FCoreStyle::GetDefaultFontStyle("Regular", Size)).ColorAndOpacity(Color);
	}
	FText Say(const TCHAR* Text) { return FText::FromString(Text); }
}

TSharedRef<SWidget> SOffroadPanel::MakeButton(const TAttribute<FText>& Label, const FSimpleDelegate& Action)
{
	return SNew(SButton)
		.IsFocusable(false)
		.HAlign(HAlign_Center)
		.ContentPadding(FMargin(6, 4))
		.OnClicked_Lambda([Action] { Action.ExecuteIfBound(); return FReply::Handled(); })
		[ Words(Label, 10, FSlateColor(Ink)) ];
}

FReply SOffroadPanel::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	// Un clic a cote du champ d'adresse rend le clavier au jeu.
	FSlateApplication::Get().SetAllUserFocusToGameViewport();
	return FReply::Handled();
}

void SOffroadPanel::JoinTyped()
{
	FSlateApplication::Get().SetAllUserFocusToGameViewport();
	if (Session.IsValid() && Address) { Session->Join(Address->GetText().ToString()); }
}

// Ouvrir sa partie, ou rejoindre celle d'un ami.
TSharedRef<SWidget> SOffroadPanel::MakeTogether()
{
	using EState = UOffroadSession::EState;
	const TWeakObjectPtr<UOffroadSession> Game = Session;
	const auto Only = [Game](EState Wanted)
	{
		return TAttribute<EVisibility>::CreateLambda([Game, Wanted] { return Game.IsValid() && Game->GetState() == Wanted ? EVisibility::Visible : EVisibility::Collapsed; });
	};
	const auto Hint = [](const TCHAR* Text)
	{
		return SNew(STextBlock).AutoWrapText(true).Font(FCoreStyle::GetDefaultFontStyle("Regular", 9)).ColorAndOpacity(FSlateColor(Dim)).Text(Say(Text));
	};
	const FSimpleDelegate Leave = FSimpleDelegate::CreateLambda([Game] { if (Game.IsValid()) { Game->Leave(); } });
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight() [ Words(Say(TEXT("Jouer à deux")), 11, FSlateColor(Warm)) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 3, 0, 5)
		[
			SNew(STextBlock).AutoWrapText(true).Font(FCoreStyle::GetDefaultFontStyle("Regular", 11)).ColorAndOpacity(FSlateColor(Ink))
			.Text_Lambda([Game] { return FText::FromString(Game.IsValid() ? Game->Describe() : FString()); })
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SVerticalBox).Visibility(Only(EState::Alone))
			+ SVerticalBox::Slot().AutoHeight() [ MakeButton(Say(TEXT("Ouvrir ma partie")), FSimpleDelegate::CreateLambda([Game] { if (Game.IsValid()) { Game->Open(); } })) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 5, 0, 0)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(0, 0, 4, 0)
				[
					SAssignNew(Address, SEditableTextBox)
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 11))
					.HintText(Say(TEXT("adresse de ton ami")))
					.Text(FText::FromString(Game.IsValid() ? Game->GetLastAddress() : FString()))
					.SelectAllTextWhenFocused(true)
					.OnKeyDownHandler_Lambda([](const FGeometry&, const FKeyEvent& Key)
					{
						if (Key.GetKey() != EKeys::Escape) { return FReply::Unhandled(); }
						FSlateApplication::Get().SetAllUserFocusToGameViewport();
						return FReply::Handled();
					})
					.OnTextCommitted_Lambda([this](const FText&, ETextCommit::Type How) { if (How == ETextCommit::OnEnter) { JoinTyped(); } })
				]
				+ SHorizontalBox::Slot().AutoWidth() [ MakeButton(Say(TEXT("Rejoindre")), FSimpleDelegate::CreateSP(this, &SOffroadPanel::JoinTyped)) ]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0) [ Hint(TEXT("Rejoindre un ami quitte ta partie. Tu la reprendras ensuite à ton dernier alpage.")) ]
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SVerticalBox).Visibility(Only(EState::Open))
			+ SVerticalBox::Slot().AutoHeight() [ MakeButton(Say(TEXT("Fermer ma partie")), Leave) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)
			[ Hint(TEXT("Dans la même maison, cette adresse suffit. Par internet, le plus simple est Tailscale, connecté sur les deux PC : une adresse en 100 s'affiche alors ici. Sinon, il faut l'adresse publique de ta box et le port 7777 en UDP ouvert vers ce PC.")) ]
		]
		+ SVerticalBox::Slot().AutoHeight() [ SNew(SBox).Visibility(Only(EState::Joining)) [ MakeButton(Say(TEXT("Annuler")), Leave) ] ]
		+ SVerticalBox::Slot().AutoHeight() [ SNew(SBox).Visibility(Only(EState::Visiting)) [ MakeButton(Say(TEXT("Quitter la partie")), Leave) ] ];
}

TSharedRef<SWidget> SOffroadPanel::MakeSave(const TWeakObjectPtr<AOffroadSave>& Save)
{
	const TWeakObjectPtr<UOffroadSession> Game = Session;
	const auto IsMine = [Save, Game] { return Save.IsValid() && !(Game.IsValid() && Game->GetState() == UOffroadSession::EState::Visiting); };
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center) [ Words(Say(TEXT("Ma partie")), 11, FSlateColor(Warm)) ]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBox).Visibility_Lambda([IsMine] { return IsMine() ? EVisibility::Visible : EVisibility::Collapsed; })
				[
					MakeButton(TAttribute<FText>::CreateLambda([this] { return Say(FPlatformTime::Seconds() < SureUntil ? TEXT("Sûr ? Clique encore") : TEXT("Recommencer à zéro")); }), FSimpleDelegate::CreateLambda([this, Save]
					{
						if (FPlatformTime::Seconds() < SureUntil) { SureUntil = -1.0; if (Save.IsValid()) { Save->StartOver(); } }
						else { SureUntil = FPlatformTime::Seconds() + 4.0; }
					}))
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 3, 0, 0)
		[
			SNew(STextBlock).AutoWrapText(true).Font(FCoreStyle::GetDefaultFontStyle("Regular", 10)).ColorAndOpacity(FSlateColor(Ink))
			.Text_Lambda([Save, IsMine] { return IsMine() ? FText::FromString(Save->Describe()) : Say(Save.IsValid() ? TEXT("") : TEXT("Ici, rien n'est enregistré chez toi : cette partie n'est pas la tienne.")); })
		];
}

// Un reglage de confort : son nom, un curseur, le pourcentage.
TSharedRef<SWidget> SOffroadPanel::MakeComfort(const TCHAR* Name, float (*Get)(), void (*Set)(float), float Most, TSharedPtr<SSlider>* Out)
{
	TSharedPtr<SSlider> Slider;
	const TSharedRef<SWidget> Row = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center) [ SNew(SBox).WidthOverride(174) [ Words(Say(Name), 11, FSlateColor(Warm)) ] ]
		+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
		[
			SAssignNew(Slider, SSlider)
			.IsFocusable(false)
			.PreventThrottling(true)
			.SliderBarColor(FSlateColor(Dim))
			.SliderHandleColor(FSlateColor(Warm))
			.Value_Lambda([Get, Most] { return Get() / Most; })
			.OnValueChanged_Lambda([Set, Most](float Position) { Set(FMath::RoundToFloat(Position * Most * 20.0f) / 20.0f); })
			.OnMouseCaptureEnd_Lambda([] { OffroadComfort::Save(); })
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[ SNew(SBox).WidthOverride(50).HAlign(HAlign_Right) [ Words(TAttribute<FText>::CreateLambda([Get] { return FText::FromString(FString::Printf(TEXT("%d %%"), FMath::RoundToInt32(Get() * 100.0f))); }), 10, FSlateColor(Dim)) ] ];
	if (Out) { *Out = Slider; }
	return Row;
}

// L'heure qu'il est : un curseur de minuit a minuit, quatre moments tout prets, et la vitesse du temps.
TSharedRef<SWidget> SOffroadPanel::MakeHour(const FArguments& InArgs)
{
	const TAttribute<double> Hour = InArgs._Hour, Pace = InArgs._Pace;
	const FOnHourChosen Go = InArgs._OnHour, Run = InArgs._OnPace;
	const auto Moment = [&](const TCHAR* Name, double At) { return MakeButton(Say(Name), FSimpleDelegate::CreateLambda([Go, At] { Go.ExecuteIfBound(At); })); };
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center) [ SNew(SBox).WidthOverride(56) [ Words(Say(TEXT("Heure")), 11, FSlateColor(Warm)) ] ]
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
			[
				SAssignNew(HourSlider, SSlider)
				.IsFocusable(false)
				.PreventThrottling(true)
				.SliderBarColor(FSlateColor(Dim))
				.SliderHandleColor(FSlateColor(Warm))
				.Value_Lambda([Hour] { return static_cast<float>(Hour.Get(12.0) / 24.0); })
				.OnValueChanged_Lambda([Go](float Position) { Go.ExecuteIfBound(FMath::Clamp(Position * 24.0, 0.0, 23.99)); })
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[ SNew(SBox).WidthOverride(50).HAlign(HAlign_Right) [ Words(TAttribute<FText>::CreateLambda([Hour] { return FText::FromString(AOffroadTerrain::HourText(Hour.Get(12.0))); }), 11, FSlateColor(Ink)) ] ]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 4, 0) [ Moment(TEXT("Matin"), 7.6) ]
			+ SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 4, 0) [ Moment(TEXT("Midi"), 13.0) ]
			+ SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 4, 0) [ Moment(TEXT("Soir"), 19.4) ]
			+ SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 4, 0) [ Moment(TEXT("Nuit"), 23.5) ]
			+ SHorizontalBox::Slot().FillWidth(1.9)
			[
				MakeButton(TAttribute<FText>::CreateLambda([Pace] { const double P = Pace.Get(1.0); return Say(P <= 0.0 ? TEXT("Temps : arrêté") : P > 1.5 ? TEXT("Temps : rapide") : TEXT("Temps : normal")); }),
					FSimpleDelegate::CreateLambda([Pace, Run] { const double P = Pace.Get(1.0); Run.ExecuteIfBound(P <= 0.0 ? 1.0 : P > 1.5 ? 0.0 : offroad::DayClock::FastPace); }))
			]
		];
}

TSharedRef<SWidget> SOffroadPanel::MakeRow(Fader Which)
{
	const FSlateBrush* Plain = FCoreStyle::Get().GetBrush("WhiteBrush");
	const TWeakObjectPtr<AOffroadSoundscape> Mixer = Sound;
	return SNew(SHorizontalBox)
		// Le voyant : ce son joue en ce moment.
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)
		[
			SNew(SBox).WidthOverride(8).HeightOverride(8).Visibility(Which == Fader::General ? EVisibility::Hidden : EVisibility::Visible)
			[
				SNew(SImage).Image(Plain).ColorAndOpacity_Lambda([Mixer, Which]
				{
					const float Now = Mixer.IsValid() ? Mixer->ActivityOf(Which) : 0.0f;
					return FSlateColor(FMath::Lerp(FLinearColor(0.10f, 0.10f, 0.09f), FLinearColor(0.35f, 1.0f, 0.30f), FMath::Clamp(FMath::Sqrt(FMath::Max(0.0f, Now - 0.01f)) * 1.6f, 0.0f, 1.0f)));
				})
			]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(158) [ Words(FText::FromString(OffroadShapes::ToF(InfoOf(Which).Label)), 11, FSlateColor(Which == Fader::General ? Warm : Ink)) ]
		]
		+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
		[
			SAssignNew(Sliders[static_cast<int32>(Which)], SSlider)
			.IsFocusable(false)
			.PreventThrottling(true)
			.SliderBarColor(FSlateColor(Dim))
			.SliderHandleColor(FSlateColor(Warm))
			.Value_Lambda([Mixer, Which] { return Mixer.IsValid() ? PositionOf(Mixer->GetLevels().Of(Which)) : 0.5f; })
			.OnValueChanged_Lambda([Mixer, Which](float Position)
			{
				// Un petit cran au milieu, pour retrouver facilement le volume d'origine.
				if (Mixer.IsValid()) { Mixer->SetLevel(Which, FMath::Abs(Position - 0.5f) < 0.012f ? 1.0f : GainAt(Position)); }
			})
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(50)
			[
				SNew(SButton)
				.IsFocusable(false)
				.ButtonStyle(FCoreStyle::Get(), "NoBorder")
				.HAlign(HAlign_Right)
				.ToolTipText(Say(TEXT("Cliquer pour revenir à 100 %")))
				.OnClicked_Lambda([Mixer, Which] { if (Mixer.IsValid()) { Mixer->SetLevel(Which, 1.0f); } return FReply::Handled(); })
				[
					Words(TAttribute<FText>::CreateLambda([Mixer, Which] { return FText::FromString(FString::Printf(TEXT("%d %%"), Mixer.IsValid() ? FMath::RoundToInt32(Mixer->GetLevels().Of(Which) * 100.0f) : 100)); }),
						10, TAttribute<FSlateColor>::CreateLambda([Mixer, Which] { return FSlateColor(Mixer.IsValid() && FMath::Abs(Mixer->GetLevels().Of(Which) - 1.0f) > 0.004f ? Warm : Dim); }))
				]
			]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6, 0, 0, 0)
		[
			SNew(SBox).WidthOverride(48).Visibility(Which == Fader::General ? EVisibility::Hidden : EVisibility::Visible)
			[
				SNew(SButton)
				.IsFocusable(false)
				.HAlign(HAlign_Center)
				.ContentPadding(FMargin(2, 1))
				.ToolTipText(Say(TEXT("Écouter ce son tout seul, 4 secondes")))
				.OnClicked_Lambda([Mixer, Which] { if (Mixer.IsValid()) { Mixer->Preview(Which); } return FReply::Handled(); })
				[
					Words(TAttribute<FText>::CreateLambda([Mixer, Which] { return Say(Mixer.IsValid() && Mixer->GetPreview() == Which ? TEXT("stop") : TEXT("seul")); }), 9, FSlateColor(Ink))
				]
			]
		];
}

void SOffroadPanel::Construct(const FArguments& InArgs)
{
	Sound = InArgs._Sound;
	Session = InArgs._Session;
	TSharedRef<SScrollBox> List = SNew(SScrollBox).ScrollBarAlwaysVisible(true);
	FString Group;
	for (int32 I = 1; I < FaderCount; ++I)
	{
		const Fader Which = static_cast<Fader>(I);
		const FString Title = OffroadShapes::ToF(InfoOf(Which).Group);
		if (Title != Group)
		{
			Group = Title;
			List->AddSlot().Padding(0, 12, 0, 3) [ Words(FText::FromString(Title), 11, FSlateColor(Warm)) ];
		}
		List->AddSlot().Padding(0, 3, 6, 3) [ MakeRow(Which) ];
	}
	const TWeakObjectPtr<AOffroadSoundscape> Mixer = Sound;

	// Pour essayer la grande carte sans tout parcourir.
	TSharedRef<SUniformGridPanel> Towns = SNew(SUniformGridPanel).SlotPadding(FMargin(0, 0, 4, 4));
	const TConstArrayView<OffroadMap::FPlace> Places = OffroadMap::Places();
	const FOnPlaceChosen Go = InArgs._OnPlace;
	for (int32 I = 0; I < Places.Num(); ++I)
	{
		Towns->AddSlot(I % 3, I / 3) [ MakeButton(Say(Places[I].Name), FSimpleDelegate::CreateLambda([Go, I] { Go.ExecuteIfBound(I); })) ];
	}

	ChildSlot.HAlign(HAlign_Right).VAlign(VAlign_Fill)
	[
		// Unreal adapte deja l'interface a la hauteur de l'ecran.
		SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Back).Padding(FMargin(16, 14))
		[
			SNew(SBox).WidthOverride(PanelWidth - 32.0f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center) [ Words(Say(TEXT("RÉGLAGES")), 14, FSlateColor(Warm)) ]
					+ SHorizontalBox::Slot().AutoWidth() [ MakeButton(Say(TEXT("fermer (O)")), InArgs._OnClose) ]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 4, 0) [ MakeButton(InArgs._RainLabel, InArgs._OnRain) ]
					+ SHorizontalBox::Slot().FillWidth(1) [ MakeButton(Say(TEXT("Jeep au garage")), InArgs._OnGarage) ]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 8, 0) [ MakeButton(InArgs._FlyLabel, InArgs._OnFly) ]
					+ SHorizontalBox::Slot().FillWidth(2.05).VAlign(VAlign_Center)
					[
						SNew(STextBlock).AutoWrapText(true).Font(FCoreStyle::GetDefaultFontStyle("Regular", 9)).ColorAndOpacity(FSlateColor(Dim))
						.Text(Say(TEXT("Espace : monter. Ctrl : descendre. Maj : très vite. Molette : régler la vitesse.")))
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0) [ MakeHour(InArgs) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0) [ Words(Say(TEXT("Envoyer la jeep à")), 11, FSlateColor(Warm)) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 3, 0, 0) [ Towns ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0) [ Words(Say(TEXT("Carte : relief et photos © swisstopo, modifiés pour le jeu")), 9, FSlateColor(Dim)) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 0) [ MakeComfort(TEXT("Sensibilité du volant"), &OffroadComfort::Steering, &OffroadComfort::SetSteering, OffroadComfort::MostSteering, &SteeringSlider) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0) [ MakeComfort(TEXT("Secousses de la caméra"), &OffroadComfort::HeadMotion, &OffroadComfort::SetHeadMotion, OffroadComfort::MostHeadMotion) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0) [ MakeComfort(TEXT("Poussière et fumée"), &OffroadComfort::Spray, &OffroadComfort::SetSpray, OffroadComfort::MostSpray) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 0) [ MakeSave(InArgs._Save) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 0) [ MakeTogether() ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 14, 6, 0) [ MakeRow(Fader::General) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
				[
					SNew(STextBlock).AutoWrapText(true).Font(FCoreStyle::GetDefaultFontStyle("Regular", 9)).ColorAndOpacity(FSlateColor(Dim))
					.Text(Say(TEXT("Point vert : ce son joue maintenant. « seul » : l'écouter sans les autres. Clic sur le pourcentage : revenir à 100 %. Clic maintenu sur le jeu : regarder autour.")))
				]
				+ SVerticalBox::Slot().FillHeight(1).Padding(0, 2, 0, 0) [ List ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
					[
						Words(TAttribute<FText>::CreateLambda([Mixer] { return Say(Mixer.IsValid() && Mixer->HasUnsavedLevels() ? TEXT("Enregistrement…") : TEXT("Enregistré dans Reglages/sons.txt")); }), 9, FSlateColor(Dim))
					]
					+ SHorizontalBox::Slot().AutoWidth()
					[
						MakeButton(Say(TEXT("Tout à 100 %")), FSimpleDelegate::CreateLambda([Mixer] { if (Mixer.IsValid()) { Mixer->ResetLevels(); } }))
					]
				]
			]
		]
	];
}
