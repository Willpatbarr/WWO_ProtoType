#include "UI/WWOLaunchMenu.h"
#include "Fonts/CompositeFont.h"
#include "Misc/Paths.h"
#include "UI/WWOSettingsMenu.h"
#include "UI/WWOUI.h"
#include "UI/WWOMenuCursor.h"
#include "Net/WWONetSubsystem.h"
#include "Player/WWOPlayerController.h"
#include "Systems/WWOLoadoutSubsystem.h"
#include "Systems/WWOSound.h"
#include "Data/WWOData.h"
#include "WWOTypes.h"
#include "WWOVersion.h"
#include "WhatWasOurs.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/EditableTextBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScrollBox.h"
#include "Components/ScrollBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "HAL/PlatformTime.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"

namespace
{
	constexpr float K = WWOUI::K;
	constexpr double SearchEvery = 4.0; // s between automatic searches while the Join list shows
	constexpr double StartGiveUp = 10.0; // s after START before the button comes back (a join that went nowhere)
}

void UWWOLaunchMenu::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	WidgetTree->RootWidget = WidgetTree->ConstructWidget<UOverlay>();
	SetCursor(EMouseCursor::None); // the menu draws the ring cursor instead (NativePaint)
}

int32 UWWOLaunchMenu::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const int32 Layer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	if (!bOpen) return Layer;
	WWOUI::PaintCursor(this, AllottedGeometry, OutDrawElements, Layer + 1);
	return Layer + 1;
}

UButton* UWWOLaunchMenu::Boxed(UWidget* Inside, const FLinearColor& Fill, const FLinearColor& Edge, float EdgeWidth, const FMargin& Padding, TFunction<void()> Fn)
{
	UButton* B = WWOUI::Button(WidgetTree, Inside, WWOUI::CardLook(Fill, Edge, EdgeWidth, Padding, VAlign_Center));
	Handlers.Add(WWOUI::OnClick(B, this, MoveTemp(Fn)));
	return B;
}

UButton* UWWOLaunchMenu::Choice(const FString& Title, const FString& Sub, bool bOn, TFunction<void()> Fn, float TitlePx, const FString& Tag)
{
	UWidgetTree* Tree = WidgetTree;
	const FLinearColor A = WWOUI::Accent(this);
	UHorizontalBox* Row = Tree->ConstructWidget<UHorizontalBox>();
	// The picked one carries the accent: a bar down its left edge, its outline and a tinted fill.
	UBorder* Mark = Tree->ConstructWidget<UBorder>();
	Mark->SetBrushColor(WWO::Lin(bOn ? A : FLinearColor(1, 1, 1, 0.12f)));
	USizeBox* MarkBox = Tree->ConstructWidget<USizeBox>();
	MarkBox->SetWidthOverride(3.f * K);
	MarkBox->AddChild(Mark);
	Row->AddChildToHorizontalBox(MarkBox)->SetVerticalAlignment(VAlign_Fill);
	UVerticalBox* Words = Tree->ConstructWidget<UVerticalBox>();
	Words->AddChildToVerticalBox(WWOUI::Spaced(WidgetTree, Title, TitlePx, FLinearColor::White, 220));
	if (!Sub.IsEmpty()) Words->AddChildToVerticalBox(WWOUI::Spaced(WidgetTree, Sub, WWOUI::Type::Caption, WWOUI::Dim, 90, true))->SetPadding(FMargin(0, 6.f * K, 0, 0));
	UHorizontalBoxSlot* WordsSlot = Row->AddChildToHorizontalBox(Words);
	WordsSlot->SetSize(WWOUI::Fill());
	WordsSlot->SetVerticalAlignment(VAlign_Center);
	WordsSlot->SetPadding(FMargin(16.f * K, 0, 8.f * K, 0));
	if (!Tag.IsEmpty())
	{
		UHorizontalBoxSlot* TagSlot = Row->AddChildToHorizontalBox(WWOUI::Spaced(WidgetTree, Tag, WWOUI::Type::Caption, bOn ? A : WWOUI::Dim, 160));
		TagSlot->SetVerticalAlignment(VAlign_Center);
		TagSlot->SetPadding(FMargin(8.f * K, 0, 4.f * K, 0));
	}
	return Boxed(Row, bOn ? WWO::Lightened(WWOUI::CardColor, 0.07f) : WWOUI::CardColor, bOn ? A : WWOUI::CardEdge, bOn ? WWOUI::BoxEdgeOn : WWOUI::BoxEdge, FMargin(10.f, 12.f, 14.f, 12.f), MoveTemp(Fn));
}

UWidget* UWWOLaunchMenu::StepLabel(int32 Number, const FString& Text) const
{
	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	Row->AddChildToHorizontalBox(WWOUI::Spaced(WidgetTree, FString::Printf(TEXT("%02d"), Number), WWOUI::Type::Small, WWOUI::Accent(this), 160))->SetVerticalAlignment(VAlign_Center);
	UHorizontalBoxSlot* Slot = Row->AddChildToHorizontalBox(WWOUI::Spaced(WidgetTree, Text, WWOUI::Type::Small, WWOUI::Dim, 260));
	Slot->SetVerticalAlignment(VAlign_Center);
	Slot->SetPadding(FMargin(14.f * K, 0, 0, 0));
	return Row;
}

FString UWWOLaunchMenu::GamesSignature() const
{
	FString Text;
	if (const UWWONetSubsystem* Net = UWWONetSubsystem::Get(this))
	{
		for (const FWWOGameInfo& G : Net->Games) Text += FString::Printf(TEXT("%s|%s|%d|%d|%d;"), *G.Host, *G.Map.ToString(), G.bPvP, G.Players, G.MaxPlayers);
	}
	return Text;
}

void UWWOLaunchMenu::SetWorldHidden(bool bHidden)
{
	// The page is opaque: the paused arena behind it needn't be drawn. (The character menu's
	// preview is a scene capture of its own and still renders.)
	if (UGameViewportClient* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr) Viewport->bDisableWorldRendering = bHidden;
}

FString UWWOLaunchMenu::StatusLine() const
{
	// The network's last word: on the title (a lost connection), while looking for games, and
	// while a game is starting. Not beside the host and local choices, where a search that
	// finished late would say "no games found".
	const UWWONetSubsystem* Net = UWWONetSubsystem::Get(this);
	// Hosting or joining needs a gamer tag first (once everything else is picked, that is what's missing;
	// or once Join by address or Start was pressed without one).
	if (bSetup && StartedAt <= 0.0 && NeedsTag() && (CanStart() || bAskedForTag)) return TEXT("Enter a gamer tag to ") + FString(Connection == ConnJoin ? TEXT("join") : TEXT("host"));
	if (!Net || (bSetup && Connection != ConnJoin && StartedAt <= 0.0)) return FString();
	return Net->Status;
}

// --- Open, close, steps ------------------------------------------------------------------------

void UWWOLaunchMenu::Open()
{
	bOpen = true;
	bSetup = false;
	Connection = ConnNone;
	Mode = ModeNone;
	Map = NAME_None;
	Game = INDEX_NONE;
	StartedAt = 0.0;
	bAskedForTag = false;
	if (const UWWONetSubsystem* Net = UWWONetSubsystem::Get(this)) TypedAddress = Net->GetLastJoinAddress();
	SetVisibility(ESlateVisibility::Visible);
	SetWorldHidden(true);
	Rebuild();
}

void UWWOLaunchMenu::NativeDestruct()
{
	SetWorldHidden(false); // the map it started is loading: that one is drawn
	Super::NativeDestruct();
}

void UWWOLaunchMenu::Close()
{
	SetWorldHidden(false);
	bOpen = false;
	SetVisibility(ESlateVisibility::Collapsed);
}

void UWWOLaunchMenu::Back()
{
	// One choice back at a time, then the title.
	if (!bSetup || StartedAt > 0.0) return;
	if (!Map.IsNone() || Game != INDEX_NONE) { Map = NAME_None; Game = INDEX_NONE; GameKey.Reset(); }
	else if (Mode != ModeNone) Mode = ModeNone;
	else if (Connection != ConnNone) Connection = ConnNone;
	else bSetup = false;
	UWWOSound::PlayFlat(this, "ui_close");
	Rebuild();
}

void UWWOLaunchMenu::Play()
{
	bSetup = true;
	Rebuild();
}

void UWWOLaunchMenu::ChooseConnection(int32 Choice)
{
	if (StartedAt > 0.0) return;
	bSetup = true;
	Connection = Choice;
	bAskedForTag = false;
	Mode = ModeNone;
	Map = NAME_None;
	Game = INDEX_NONE;
	GameKey.Reset();
	UWWONetSubsystem* Net = UWWONetSubsystem::Get(this);
	if (Net) Net->Status.Reset(); // the last search's or the last game's word doesn't belong to this choice
	if (Connection == ConnJoin)
	{
		// Look right away; NativeTick keeps looking while the list shows.
		if (Net) Net->FindGames();
		NextSearch = FPlatformTime::Seconds() + SearchEvery;
	}
	Rebuild();
}

void UWWOLaunchMenu::ChooseMode(int32 Choice)
{
	if (StartedAt > 0.0 || Connection == ConnNone || Connection == ConnJoin || Connection == ConnTester) return;
	Mode = Choice;
	// The picked map stays if it suits the new mode too.
	const FWWOMapInfo* Info = UWWONetSubsystem::FindMap(Map);
	if (!Info || !(Mode == ModePvP ? Info->bPvP : Info->bPvE)) Map = NAME_None;
	Rebuild();
}

void UWWOLaunchMenu::ChooseMap(FName Level)
{
	if (StartedAt > 0.0 || Mode == ModeNone) return;
	Map = Level;
	Rebuild();
}

void UWWOLaunchMenu::ChooseGame(int32 Index)
{
	const UWWONetSubsystem* Net = UWWONetSubsystem::Get(this);
	if (StartedAt > 0.0 || Connection != ConnJoin || !Net || !Net->Games.IsValidIndex(Index)) return;
	if (Net->Games[Index].Players >= Net->Games[Index].MaxPlayers) return; // full
	Game = Index;
	GameKey = Net->Games[Index].Host + TEXT("|") + Net->Games[Index].Map.ToString();
	Rebuild();
}

bool UWWOLaunchMenu::CanStart() const
{
	if (!bSetup || StartedAt > 0.0) return false;
	if (Connection == ConnJoin) return Game != INDEX_NONE;
	if (Connection == ConnTester) return true;
	return Connection != ConnNone && Mode != ModeNone && !Map.IsNone();
}

bool UWWOLaunchMenu::NeedsTag() const
{
	const UWWONetSubsystem* Net = UWWONetSubsystem::Get(this);
	return (Connection == ConnHost || Connection == ConnJoin) && (!Net || Net->GetGamerTag().IsEmpty());
}

void UWWOLaunchMenu::OnTagChanged(const FText& Text)
{
	// Kept as it is typed (cleaned: letters, digits, _ and - only); the box shows the cleaned tag.
	UWWONetSubsystem* Net = UWWONetSubsystem::Get(this);
	if (!Net) return;
	Net->SetGamerTag(Text.ToString());
	if (TagBox && Net->GetGamerTag() != Text.ToString()) TagBox->SetText(FText::FromString(Net->GetGamerTag()));
	if (StatusText) StatusText->SetText(FText::FromString(StatusLine()));
}

void UWWOLaunchMenu::OnAddressChanged(const FText& Text)
{
	TypedAddress = Text.ToString();
}

void UWWOLaunchMenu::OnAddressCommitted(const FText& Text, ETextCommit::Type How)
{
	TypedAddress = Text.ToString();
	if (How == ETextCommit::OnEnter) JoinByAddress(TypedAddress);
}

void UWWOLaunchMenu::JoinByAddress(const FString& Typed)
{
	UWWONetSubsystem* Net = UWWONetSubsystem::Get(this);
	if (!Net || !bSetup || Connection != ConnJoin || StartedAt > 0.0) return;
	TypedAddress = Typed;
	if (NeedsTag()) // nobody joins without a name for the others to see
	{
		bAskedForTag = true;
		if (StatusText) StatusText->SetText(FText::FromString(StatusLine().ToUpper()));
		if (TagBox) TagBox->SetKeyboardFocus();
		return;
	}
	UE_LOG(LogWWO, Display, TEXT("Launch: joining by address \"%s\""), *Typed);
	if (!Net->JoinTyped(Typed))
	{
		if (StatusText) StatusText->SetText(FText::FromString(StatusLine().ToUpper()));
		if (AddressBox) AddressBox->SetKeyboardFocus();
		return;
	}
	StartedAt = FPlatformTime::Seconds();
	Rebuild();
}

void UWWOLaunchMenu::Start()
{
	UWWONetSubsystem* Net = UWWONetSubsystem::Get(this);
	if (!Net || !CanStart()) return;
	if (NeedsTag()) // nobody hosts or joins without a name for the others to see
	{
		bAskedForTag = true;
		if (StatusText) StatusText->SetText(FText::FromString(StatusLine()));
		if (TagBox) TagBox->SetKeyboardFocus();
		return;
	}
	const bool bPvP = Mode == ModePvP;
	const FWWOMapInfo* Info = UWWONetSubsystem::FindMap(Map);
	UE_LOG(LogWWO, Display, TEXT("Launch: starting (%s)"), *DebugState());
	StartedAt = FPlatformTime::Seconds();
	switch (Connection)
	{
	case ConnHost: Net->Host(Map, bPvP); break; // bots: the host's Bots setting (Settings, Enemies)
	// Alone, PvP is against bots: enough to fill both teams of the map's size.
	case ConnLocal: Net->PlayLocal(Map, bPvP, bPvP && Info ? Info->TeamSize * 2 - 1 : -1); break;
	case ConnJoin: Net->JoinGame(Game); break;
	case ConnTester: Net->PlayTester(); break;
	default: break;
	}
	Rebuild();
}

FString UWWOLaunchMenu::DebugState() const
{
	if (!bSetup) return TEXT("title");
	static const TCHAR* const Conns[] = { TEXT("none"), TEXT("host"), TEXT("join"), TEXT("local"), TEXT("tester") };
	static const TCHAR* const Modes[] = { TEXT("none"), TEXT("pvp"), TEXT("pve") };
	return FString::Printf(TEXT("setup %s %s %s%s%s"), Conns[Connection + 1], Modes[Mode + 1], Map.IsNone() ? TEXT("-") : *Map.ToString(),
		Game != INDEX_NONE ? *FString::Printf(TEXT(" game %d"), Game) : TEXT(""), CanStart() ? TEXT(" ready") : TEXT(""));
}

void UWWOLaunchMenu::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (!bOpen) return;
	UWWONetSubsystem* Net = UWWONetSubsystem::Get(this);
	if (StatusText) StatusText->SetText(FText::FromString(StatusLine().ToUpper()));
	// Settings is see-through and the character menu has its preview: with either up, the world draws.
	if (const AWWOPlayerController* PC = Cast<AWWOPlayerController>(GetOwningPlayer()))
	{
		SetWorldHidden(!(PC->IsCharacterMenuOpen() || (PC->GetSettingsMenu() && PC->GetSettingsMenu()->IsOpen())));
	}
	const double Now = FPlatformTime::Seconds();
	if (StartedAt > 0.0 && Now - StartedAt > StartGiveUp)
	{
		StartedAt = 0.0; // it never left this screen: offer the button again
		Rebuild();
	}
	if (!bSetup || Connection != ConnJoin || !Net || StartedAt > 0.0) return;
	// The games on the network: search again every few seconds.
	if (!Net->bSearching && Now >= NextSearch)
	{
		Net->FindGames();
		NextSearch = Now + SearchEvery;
	}
	if (EmptyListText) EmptyListText->SetText(FText::FromString(EmptyListLine()));
	bSeenSearching = Net->bSearching;
	// Someone typing an address or a gamer tag: a rebuild would take the box (and its caret) away. The list catches up after.
	if ((AddressBox && AddressBox->HasKeyboardFocus()) || (TagBox && TagBox->HasKeyboardFocus())) return;
	if (Net->GamesSerial != SeenGames && GamesSignature() == ShownGames)
	{
		SeenGames = Net->GamesSerial; // the same games as are showing: leave the list alone (no dropped click, no jump to the top)
		for (int32 i = 0; i < Net->Games.Num(); ++i)
		{
			if (!GameKey.IsEmpty() && Net->Games[i].Host + TEXT("|") + Net->Games[i].Map.ToString() == GameKey) Game = i;
		}
	}
	else if (Net->GamesSerial != SeenGames)
	{
		// Keep the picked game picked if it's still there.
		Game = INDEX_NONE;
		for (int32 i = 0; i < Net->Games.Num(); ++i)
		{
			if (!GameKey.IsEmpty() && Net->Games[i].Host + TEXT("|") + Net->Games[i].Map.ToString() == GameKey) Game = i;
		}
		if (Game == INDEX_NONE) GameKey.Reset();
		Rebuild();
	}
}

FString UWWOLaunchMenu::EmptyListLine() const
{
	const UWWONetSubsystem* Net = UWWONetSubsystem::Get(this);
	if (!Net || Net->Games.Num() > 0) return FString();
	return Net->bSearching ? TEXT("Searching...")
		: TEXT("No games found on this network yet; the list refreshes on its own. A friend somewhere else: type their address below.");
}

// --- Building ----------------------------------------------------------------------------------

void UWWOLaunchMenu::Rebuild()
{
	UOverlay* Root = Cast<UOverlay>(WidgetTree->RootWidget);
	if (!Root) return;
	Root->ClearChildren();
	Handlers.Reset();
	StatusText = nullptr;
	EmptyListText = nullptr;
	AddressBox = nullptr;
	if (const UWWONetSubsystem* Net = UWWONetSubsystem::Get(this))
	{
		SeenGames = Net->GamesSerial;
		bSeenSearching = Net->bSearching;
	}
	ShownGames = GamesSignature();
	UBorder* Page = WidgetTree->ConstructWidget<UBorder>();
	Page->SetBrushColor(WWO::Lin(WWOUI::PageColor));
	Page->SetPadding(FMargin(40.f * K, 12.f * K, 40.f * K, 28.f * K));
	Page->SetContent(bSetup ? BuildSetup() : BuildTitle());
	UOverlaySlot* PageSlot = Root->AddChildToOverlay(Page);
	PageSlot->SetHorizontalAlignment(HAlign_Fill);
	PageSlot->SetVerticalAlignment(VAlign_Fill);
}

UWidget* UWWOLaunchMenu::BuildTitle()
{
	UWidgetTree* Tree = WidgetTree;
	TWeakObjectPtr<UWWOLaunchMenu> WeakThis = this;
	TWeakObjectPtr<APlayerController> WeakPC = GetOwningPlayer();
	const FLinearColor A = WWOUI::Accent(this);
	UOverlay* Whole = Tree->ConstructWidget<UOverlay>();

	// The middle: the mark, the name, a rule, then PLAY.
	UVerticalBox* Middle = Tree->ConstructWidget<UVerticalBox>();
	// (The old "//" mark above the name is gone; its room is kept so nothing else moves.)
	UTextBlock* OldMark = WWOUI::Spaced(WidgetTree, TEXT("//"), WWOUI::Type::Display, A, 0);
	OldMark->SetVisibility(ESlateVisibility::Hidden);
	Middle->AddChildToVerticalBox(OldMark)->SetHorizontalAlignment(HAlign_Center);
	UTextBlock* Name = WWOUI::Spaced(WidgetTree, TEXT("WHAT WAS OURS"), 84.f, FLinearColor::White, 520);
	WWOUI::SetWeight(Name, WWOUI::EWeight::Bold);
	// The name is the wordmark logo, as wide as the text it replaced (which keeps its room under it).
	UVerticalBoxSlot* NameSlot = Middle->AddChildToVerticalBox(WWOUI::MakeLogo(Tree, true, FVector2D(1060.f, 132.5f) * K, Name));
	NameSlot->SetHorizontalAlignment(HAlign_Center);
	NameSlot->SetPadding(FMargin(0, 14.f * K, 0, 0));
	USizeBox* RuleBox = Tree->ConstructWidget<USizeBox>();
	RuleBox->SetWidthOverride(560.f * K);
	RuleBox->AddChild(WWOUI::Rule(Tree, WWOUI::RuleColor));
	UVerticalBoxSlot* RuleSlot = Middle->AddChildToVerticalBox(RuleBox);
	RuleSlot->SetHorizontalAlignment(HAlign_Center);
	RuleSlot->SetPadding(FMargin(0, 26.f * K, 0, 0));

	UTextBlock* PlayLabel = WWOUI::Spaced(WidgetTree, TEXT("PLAY"), WWOUI::Type::Display, FLinearColor::White, 700);
	WWOUI::SetWeight(PlayLabel, WWOUI::EWeight::Light); // PLAY stays in Poppins Light, as it was
	PlayLabel->SetJustification(ETextJustify::Center);
	UOverlay* PlayInside = Tree->ConstructWidget<UOverlay>();
	UOverlaySlot* PlayLabelSlot = PlayInside->AddChildToOverlay(PlayLabel);
	PlayLabelSlot->SetHorizontalAlignment(HAlign_Center);
	PlayLabelSlot->SetVerticalAlignment(VAlign_Center);
	UButton* PlayButton = Boxed(PlayInside, WWO::Lightened(WWOUI::CardColor, 0.05f), A, WWOUI::BoxEdgeOn, FMargin(0), [WeakThis] { if (WeakThis.IsValid()) WeakThis->Play(); });
	UVerticalBoxSlot* PlaySlot = Middle->AddChildToVerticalBox(WWOUI::Sized(Tree, PlayButton, 460.f, 124.f));
	PlaySlot->SetHorizontalAlignment(HAlign_Center);
	PlaySlot->SetPadding(FMargin(0, 64.f * K, 0, 0));

	// Under it, the small ones.
	UHorizontalBox* Links = Tree->ConstructWidget<UHorizontalBox>();
	auto Link = [&](const FString& Text, TFunction<void()> Fn)
	{
		if (Links->GetChildrenCount() > 0)
		{
			UHorizontalBoxSlot* Bar = Links->AddChildToHorizontalBox(WWOUI::Spaced(WidgetTree, TEXT("|"), WWOUI::Type::Body, WWOUI::TabBar, 0));
			Bar->SetVerticalAlignment(VAlign_Center);
			Bar->SetPadding(FMargin(18.f * K, 0));
		}
		Links->AddChildToHorizontalBox(Boxed(WWOUI::Spaced(WidgetTree, Text, WWOUI::Type::Body, FLinearColor(1, 1, 1, 0.8f), 220), FLinearColor(0, 0, 0, 0), FLinearColor(0, 0, 0, 0), 0.f, FMargin(14.f, 9.f, 10.f, 9.f), MoveTemp(Fn)));
	};
	Link(TEXT("Loadout"), [WeakPC] { if (AWWOPlayerController* PC = Cast<AWWOPlayerController>(WeakPC.Get())) PC->ToggleCharacterMenu(); });
	Link(TEXT("Settings"), [WeakPC] { if (AWWOPlayerController* PC = Cast<AWWOPlayerController>(WeakPC.Get())) PC->ToggleSettingsMenu(); });
	Link(TEXT("Quit"), [WeakPC] { if (WeakPC.IsValid()) UKismetSystemLibrary::QuitGame(WeakPC.Get(), WeakPC.Get(), EQuitPreference::Quit, false); });
	UVerticalBoxSlot* LinksSlot = Middle->AddChildToVerticalBox(Links);
	LinksSlot->SetHorizontalAlignment(HAlign_Center);
	LinksSlot->SetPadding(FMargin(0, 34.f * K, 0, 0));

	UOverlaySlot* MiddleSlot = Whole->AddChildToOverlay(Middle);
	MiddleSlot->SetHorizontalAlignment(HAlign_Center);
	MiddleSlot->SetVerticalAlignment(VAlign_Center);

	// Along the bottom: what happened last (a lost connection), and the keys.
	StatusText = WWOUI::Spaced(WidgetTree, StatusLine(), WWOUI::Type::Small, FLinearColor(1.f, 0.72f, 0.4f), 160);
	UOverlaySlot* StatusSlot = Whole->AddChildToOverlay(StatusText);
	StatusSlot->SetHorizontalAlignment(HAlign_Center);
	StatusSlot->SetVerticalAlignment(VAlign_Bottom);
	StatusSlot->SetPadding(FMargin(0, 0, 0, 44.f * K));
	UOverlaySlot* KeysSlot = Whole->AddChildToOverlay(WWOUI::Spaced(WidgetTree, TEXT("Stick or mouse  move   ·   Cross or click  select"), WWOUI::Type::Caption, WWOUI::Faint, 120));
	KeysSlot->SetHorizontalAlignment(HAlign_Center);
	KeysSlot->SetVerticalAlignment(VAlign_Bottom);
	// Bottom right: this build, so friends can check they all have the same one (WWOVersion.h).
	UOverlaySlot* BuildSlot = Whole->AddChildToOverlay(WWOUI::Spaced(WidgetTree, TEXT("Build ") + WWOVersion::Build(), WWOUI::Type::Caption, WWOUI::Faint, 120));
	BuildSlot->SetHorizontalAlignment(HAlign_Right);
	BuildSlot->SetVerticalAlignment(VAlign_Bottom);
	return Whole;
}

UWidget* UWWOLaunchMenu::BuildSetup()
{
	UWidgetTree* Tree = WidgetTree;
	TWeakObjectPtr<UWWOLaunchMenu> WeakThis = this;
	const UWWONetSubsystem* Net = UWWONetSubsystem::Get(this);
	const FLinearColor A = WWOUI::Accent(this);
	UVerticalBox* Column = Tree->ConstructWidget<UVerticalBox>();

	// Header, as on the other menus: the game's name, where you are (one tab, open), the keys.
	WWOUI::FTabStrip Where = WWOUI::TabStrip(Tree, TArray<FString>{ FString(TEXT("GAME SETUP")) }, [](UWidget* Tab, int32) { return Tab; });
	Where.Lines[0]->SetBrushColor(WWO::Lin(A));
	UTextBlock* Keys = WWOUI::Spaced(WidgetTree, TEXT("Cross or click  select   ·   Circle or Esc  back"), WWOUI::Type::Caption, WWOUI::Faint, 120);
	Keys->SetJustification(ETextJustify::Right);
	WWOUI::AddPageHeader(Tree, Column, WWOUI::HeaderName(Tree, TEXT("WHAT WAS OURS"), true), Where.Box, Keys);

	UHorizontalBox* Body = Tree->ConstructWidget<UHorizontalBox>();
	Column->AddChildToVerticalBox(Body)->SetSize(WWOUI::Fill());

	// Left: the connection, then the mode.
	UVerticalBox* Left = Tree->ConstructWidget<UVerticalBox>();
	Left->AddChildToVerticalBox(StepLabel(1, TEXT("Connection")))->SetPadding(FMargin(0, 30.f * K, 0, 12.f * K));
	auto AddChoice = [&](UVerticalBox* To, UButton* Button)
	{
		To->AddChildToVerticalBox(WWOUI::Sized(Tree, Button, 0.f, 74.f))->SetPadding(FMargin(0, 0, 0, 10.f * K));
	};
	AddChoice(Left, Choice(TEXT("Online host"), TEXT("Start a game others can join, here or by address"), Connection == ConnHost,
		[WeakThis] { if (WeakThis.IsValid()) WeakThis->ChooseConnection(ConnHost); }));
	AddChoice(Left, Choice(TEXT("Online join"), TEXT("Find a game on your network, or type an address"), Connection == ConnJoin,
		[WeakThis] { if (WeakThis.IsValid()) WeakThis->ChooseConnection(ConnJoin); }));
	AddChoice(Left, Choice(TEXT("Local"), TEXT("Play on this machine only"), Connection == ConnLocal,
		[WeakThis] { if (WeakThis.IsValid()) WeakThis->ChooseConnection(ConnLocal); }));
	AddChoice(Left, Choice(TEXT("Firing tester"), TEXT("Tune how guns move and kick, with one target"), Connection == ConnTester,
		[WeakThis] { if (WeakThis.IsValid()) WeakThis->ChooseConnection(ConnTester); }));
	if (Connection == ConnHost || Connection == ConnLocal)
	{
		Left->AddChildToVerticalBox(StepLabel(2, TEXT("Mode")))->SetPadding(FMargin(0, 26.f * K, 0, 12.f * K));
		AddChoice(Left, Choice(TEXT("PvP"), Connection == ConnLocal ? TEXT("Team deathmatch against bots") : TEXT("Team deathmatch, up to 6 v 6"), Mode == ModePvP,
			[WeakThis] { if (WeakThis.IsValid()) WeakThis->ChooseMode(ModePvP); }));
		AddChoice(Left, Choice(TEXT("PvE"), Connection == ConnLocal ? TEXT("Wave survival") : TEXT("Wave survival together, up to 6 players"), Mode == ModePvE,
			[WeakThis] { if (WeakThis.IsValid()) WeakThis->ChooseMode(ModePvE); }));
	}
	TagBox = nullptr;
	if (Connection == ConnHost || Connection == ConnJoin)
	{
		// The gamer tag: what the others see above your health bar. Needed before START / JOIN.
		Left->AddChildToVerticalBox(StepLabel(Connection == ConnHost ? 4 : 3, TEXT("Gamer tag")))->SetPadding(FMargin(0, 26.f * K, 0, 12.f * K));
		TagBox = Tree->ConstructWidget<UEditableTextBox>();
		WWOUI::StyleTextBox(TagBox, WWOUI::Type::Title, FMargin(14.f, 10.f), A);
		TagBox->SetHintText(FText::FromString(TEXT("Type a name (letters, digits, _ -)")));
		TagBox->SetText(FText::FromString(Net ? Net->GetGamerTag() : FString()));
		TagBox->OnTextChanged.AddDynamic(this, &UWWOLaunchMenu::OnTagChanged);
		Left->AddChildToVerticalBox(WWOUI::Sized(Tree, TagBox, 0.f, 54.f));
	}
	USizeBox* LeftBox = Tree->ConstructWidget<USizeBox>();
	LeftBox->SetWidthOverride(440.f * K);
	LeftBox->AddChild(Left);
	Body->AddChildToHorizontalBox(LeftBox)->SetPadding(FMargin(0, 0, 40.f * K, 0));

	// Right: the maps (Host, Local) or the games found (Join), then the summary and START.
	UVerticalBox* Right = Tree->ConstructWidget<UVerticalBox>();
	UScrollBox* List = WWOUI::ScrollBox(Tree);
	auto AddToList = [&](UWidget* W, float Height)
	{
		if (UScrollBoxSlot* Slot = Cast<UScrollBoxSlot>(List->AddChild(Height > 0.f ? WWOUI::Sized(Tree, W, 0.f, Height) : W))) Slot->SetPadding(FMargin(0, 0, 14.f * K, 10.f * K));
	};
	FString Summary;
	if (Connection == ConnJoin)
	{
		UHorizontalBox* Title = Tree->ConstructWidget<UHorizontalBox>();
		Title->AddChildToHorizontalBox(StepLabel(2, TEXT("Games on your network")))->SetSize(WWOUI::Fill());
		Title->AddChildToHorizontalBox(Boxed(WWOUI::Spaced(WidgetTree, TEXT("Refresh"), WWOUI::Type::Caption, FLinearColor(1, 1, 1, 0.85f), 180), WWOUI::CardColor, WWOUI::CardEdge, WWOUI::BoxEdge, FMargin(14.f, 6.f, 10.f, 6.f),
			[WeakThis] { if (!WeakThis.IsValid()) return; if (UWWONetSubsystem* N = UWWONetSubsystem::Get(WeakThis.Get())) N->FindGames(); WeakThis->Rebuild(); }));
		Right->AddChildToVerticalBox(Title)->SetPadding(FMargin(0, 24.f * K, 14.f * K, 8.f * K));
		const int32 Count = Net ? Net->Games.Num() : 0;
		for (int32 i = 0; i < Count; ++i)
		{
			const FWWOGameInfo& G = Net->Games[i];
			const bool bFull = G.Players >= G.MaxPlayers;
			const FString Sub = FString::Printf(TEXT("%s  ·  %d of %d players%s"), *G.MapTitle, G.Players, G.MaxPlayers, bFull ? TEXT("  ·  full") : TEXT(""));
			AddToList(Choice(G.Host.IsEmpty() ? FString(TEXT("A game")) : G.Host + TEXT("'s game"), Sub, Game == i,
				[WeakThis, i] { if (WeakThis.IsValid()) WeakThis->ChooseGame(i); }, WWOUI::Type::Title, G.bPvP ? TEXT("PvP") : TEXT("PvE")), 74.f);
		}
		if (Count == 0)
		{
			EmptyListText = WWOUI::Spaced(WidgetTree, EmptyListLine(), WWOUI::Type::Body, WWOUI::Dim, 120, true);
			AddToList(EmptyListText, 0.f);
		}
		if (Net && Net->Games.IsValidIndex(Game)) Summary = FString::Printf(TEXT("Join  ·  %s  ·  %s"), Net->Games[Game].bPvP ? TEXT("PvP") : TEXT("PvE"), *Net->Games[Game].MapTitle);
	}
	else if (Connection == ConnTester)
	{
		Right->AddChildToVerticalBox(WWOUI::Spaced(WidgetTree, TEXT("A range with one target dummy and no enemies. The gun's settings are on the left and the player's view on the right; take control to shoot it yourself, or use the buttons to aim, fire and strafe."),
			WWOUI::Type::Body, WWOUI::Dim, 120, true))->SetPadding(FMargin(0, 34.f * K, 14.f * K, 0));
		Summary = TEXT("Firing tester  ·  Test Range");
	}
	else if (Connection != ConnNone && Mode != ModeNone)
	{
		Right->AddChildToVerticalBox(StepLabel(3, TEXT("Map")))->SetPadding(FMargin(0, 30.f * K, 0, 12.f * K));
		for (const FWWOMapInfo& Info : UWWONetSubsystem::Maps())
		{
			if (!(Mode == ModePvP ? Info.bPvP : Info.bPvE)) continue;
			const FName Level = Info.Level;
			AddToList(Choice(Info.Title, Info.Blurb, Map == Level, [WeakThis, Level] { if (WeakThis.IsValid()) WeakThis->ChooseMap(Level); }, WWOUI::Type::Heading), 80.f);
		}
		if (!Map.IsNone())
		{
			Summary = FString::Printf(TEXT("%s  ·  %s  ·  %s"), Connection == ConnHost ? TEXT("Online host") : TEXT("Local"), Mode == ModePvP ? TEXT("PvP") : TEXT("PvE"),
				*UWWONetSubsystem::MapTitle(Map));

		}
	}
	else
	{
		// Nothing to list yet: say what comes next.
		const FString Hint = Connection == ConnNone ? TEXT("Choose how to play.") : TEXT("Choose a mode.");
		Right->AddChildToVerticalBox(WWOUI::Spaced(WidgetTree, Hint, WWOUI::Type::Body, WWOUI::Faint, 140))->SetPadding(FMargin(0, 34.f * K, 0, 0));
	}
	Right->AddChildToVerticalBox(List)->SetSize(WWOUI::Fill());
	if (Connection == ConnHost)
	{
		// What a friend elsewhere types into their "join by address" box (also on the in-game Multiplayer page).
		const FString Share = UWWONetSubsystem::ShareAddresses(this);
		if (!Share.IsEmpty())
		{
			Right->AddChildToVerticalBox(WWOUI::Spaced(WidgetTree, TEXT("Friends join at  ") + Share, WWOUI::Type::Body, WWOUI::Accent(this), 140, true))
				->SetPadding(FMargin(0, 14.f * K, 14.f * K, 0));
		}
	}
	if (Connection == ConnJoin)
	{
		// Or straight to an address: a friend somewhere else, over Tailscale (its host screen shows the address).
		Right->AddChildToVerticalBox(StepLabel(4, TEXT("Or join by address")))->SetPadding(FMargin(0, 18.f * K, 14.f * K, 12.f * K));
		UHorizontalBox* Row = Tree->ConstructWidget<UHorizontalBox>();
		AddressBox = Tree->ConstructWidget<UEditableTextBox>();
		WWOUI::StyleTextBox(AddressBox, WWOUI::Type::Title, FMargin(14.f, 10.f), A);
		AddressBox->SetHintText(FText::FromString(TEXT("The host's address, like 100.101.102.103")));
		AddressBox->SetText(FText::FromString(TypedAddress));
		AddressBox->OnTextChanged.AddDynamic(this, &UWWOLaunchMenu::OnAddressChanged);
		AddressBox->OnTextCommitted.AddDynamic(this, &UWWOLaunchMenu::OnAddressCommitted);
		Row->AddChildToHorizontalBox(WWOUI::Sized(Tree, AddressBox, 0.f, 54.f))->SetSize(WWOUI::Fill());
		UTextBlock* JoinLabel = WWOUI::Spaced(WidgetTree, TEXT("Join"), WWOUI::Type::Body, FLinearColor::White, 220);
		JoinLabel->SetJustification(ETextJustify::Center);
		UButton* JoinButton = Boxed(JoinLabel, WWO::Lightened(WWOUI::CardColor, 0.05f), A, WWOUI::BoxEdgeOn, FMargin(0),
			[WeakThis] { if (WeakThis.IsValid()) WeakThis->JoinByAddress(WeakThis->TypedAddress); });
		Row->AddChildToHorizontalBox(WWOUI::Sized(Tree, JoinButton, 150.f, 54.f))->SetPadding(FMargin(10.f * K, 0, 0, 0));
		Right->AddChildToVerticalBox(Row)->SetPadding(FMargin(0, 0, 14.f * K, 0));
	}

	// The bottom row: the status, what you picked, and the big button once everything is picked.
	UHorizontalBox* Bottom = Tree->ConstructWidget<UHorizontalBox>();
	UVerticalBox* Words = Tree->ConstructWidget<UVerticalBox>();
	if (!Summary.IsEmpty()) Words->AddChildToVerticalBox(WWOUI::Spaced(WidgetTree, Summary, WWOUI::Type::Body, FLinearColor::White, 200));
	StatusText = WWOUI::Spaced(WidgetTree, StatusLine(), WWOUI::Type::Caption, FLinearColor(1.f, 0.72f, 0.4f), 140);
	Words->AddChildToVerticalBox(StatusText)->SetPadding(FMargin(0, 8.f * K, 0, 0));
	UHorizontalBoxSlot* WordsSlot = Bottom->AddChildToHorizontalBox(Words);
	WordsSlot->SetSize(WWOUI::Fill());
	WordsSlot->SetVerticalAlignment(VAlign_Center);
	if (CanStart() || StartedAt > 0.0)
	{
		const bool bStarting = StartedAt > 0.0;
		const FString Text = bStarting ? (Connection == ConnJoin ? TEXT("Joining...") : TEXT("Starting...")) : (Connection == ConnJoin ? TEXT("Join game") : TEXT("Start game"));
		UTextBlock* Label = WWOUI::Spaced(WidgetTree, Text, WWOUI::Type::Heading, bStarting ? WWOUI::Dim : FLinearColor::White, 420);
		Label->SetJustification(ETextJustify::Center);
		UOverlay* Inside = Tree->ConstructWidget<UOverlay>();
		UOverlaySlot* LabelSlot = Inside->AddChildToOverlay(Label);
		LabelSlot->SetHorizontalAlignment(HAlign_Center);
		LabelSlot->SetVerticalAlignment(VAlign_Center);
		UButton* StartButton = Boxed(Inside, WWO::Lightened(WWOUI::CardColor, 0.05f), bStarting ? WWOUI::CardEdge : A, WWOUI::BoxEdgeOn, FMargin(0), [WeakThis] { if (WeakThis.IsValid()) WeakThis->Start(); });
		Bottom->AddChildToHorizontalBox(WWOUI::Sized(Tree, StartButton, 420.f, 92.f))->SetVerticalAlignment(VAlign_Center);
	}
	Right->AddChildToVerticalBox(WWOUI::Sized(Tree, Bottom, 0.f, 92.f))->SetPadding(FMargin(0, 14.f * K, 14.f * K, 0));
	Body->AddChildToHorizontalBox(Right)->SetSize(WWOUI::Fill());
	return Column;
}
