#include "Flow/RoomScreen.h"
#include "Flow/RoomDirectory.h"
#include "Flow/RoomPortrait.h"
#include "Flow/RoomMenuMode.h"
#include "GameMode/TPSCPPGameMode.h"
#include "GameState/TPSCPPGameState.h"
#include "PlayerState/TPSCPPPlayerState.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformApplicationMisc.h"
#include "Styling/CoreStyle.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
const FLinearColor Ink(.91f, .95f, .97f);
const FLinearColor Aqua(.39f, .88f, .89f);
const FSlateRoundedBoxBrush Glass(FLinearColor(.018f, .029f, .036f, .88f), 9.f, FLinearColor(.65f, .73f, .75f, .65f),
                                  1.f);
const FSlateRoundedBoxBrush Accent(FLinearColor(.035f, .21f, .25f, .96f), 8.f, Aqua, 1.f);
TSharedRef<STextBlock> Label(const FString &Value, int32 Size = 18, FLinearColor Color = Ink)
{
	return SNew(STextBlock)
	    .Text(FText::FromString(Value))
	    .ColorAndOpacity(Color)
	    .Font(FCoreStyle::GetDefaultFontStyle(Size >= 22 ? "Bold" : "Regular", Size));
}
TSharedRef<SWidget> Button(const FString &Caption, TFunction<void()> Click, bool Primary = false)
{
	return SNew(SButton)
	    .ButtonStyle(FCoreStyle::Get(), "NoBorder")
	    .ContentPadding(0)
	    .OnClicked_Lambda([Click = MoveTemp(Click)]() {
		    Click();
		    return FReply::Handled();
	    })[SNew(SBorder).BorderImage(Primary ? &Accent : &Glass).Padding(FMargin(16, 9))[Label(Caption, 20)]];
}
void Line(const TSharedRef<SVerticalBox> &Box, TSharedRef<SWidget> Widget, float Space = 5)
{
	Box->AddSlot().AutoHeight().Padding(0, Space)[Widget];
}
TSharedRef<SWidget> Panel(TSharedRef<SWidget> Widget, float Width)
{
	return SNew(SBox).WidthOverride(Width)[SNew(SBorder).BorderImage(&Glass).Padding(20)[Widget]];
}
TSharedRef<STextBlock> Live(TFunction<FString()> Read, int32 Size = 16)
{
	return SNew(STextBlock)
	    .Text_Lambda([Read = MoveTemp(Read)]() { return FText::FromString(Read()); })
	    .ColorAndOpacity(Ink)
	    .AutoWrapText(true)
	    .Font(FCoreStyle::GetDefaultFontStyle("Regular", Size));
}
} // namespace

ATPSCPPPlayerController *URoomScreen::Controller() const
{
	return CastChecked<ATPSCPPPlayerController>(GetOwningPlayer());
}
URoomDirectory *URoomScreen::Directory() const
{
	return GetGameInstance()->GetSubsystem<URoomDirectory>();
}
TSharedRef<SWidget> URoomScreen::RebuildWidget()
{
	return SAssignNew(Body, SBox);
}

void URoomScreen::NativeDestruct()
{
	if (Portrait)
		Portrait->Destroy();
	Portrait = nullptr;
	Super::NativeDestruct();
}

void URoomScreen::ToggleLeave()
{
	if (Controller()->IsA<ARoomMenuController>())
	{
		bSearchPage = false;
		Directory()->Cancel();
	}
	else
		bConfirmLeave = !bConfirmLeave;
}

void URoomScreen::NotifyLeave()
{
	auto *PC = Controller();
	if (PC->HasAuthority())
	{
		for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
			if (auto *Other = Cast<ATPSCPPPlayerController>(It->Get()); Other && Other != PC)
				Other->ClientReturnToMainMenuWithTextReason(FText::FromString(TEXT("房主已关闭房间")));
	}
	Directory()->Leave();
}

bool URoomScreen::Update()
{
	auto *PC = Controller();
	auto *GS = GetWorld()->GetGameState<ATPSCPPGameState>();
	const auto *PS = PC->GetPlayerState<ATPSCPPPlayerState>();
	const bool Menu = PC->IsA<ARoomMenuController>();
	ERoomPage Next = ERoomPage::Hidden;
	if (Menu)
	{
		Directory()->ConsumeLaunchInvite();
		Next = bSearchPage ? ERoomPage::Search : ERoomPage::Home;
	}
	else if (GS && PS)
	{
		Directory()->ArrivedInRoom();
		const FName State = GS->GetMatchState();
		if (State != MatchState::WaitingPostMatch)
			bReturned = false;
		if (State == MatchState::WaitingPostMatch)
			Next = bReturned ? ERoomPage::Prepare : ERoomPage::Results;
		else if (!GS->IsMatchInProgress() || !PS->bRoomReady || PS->bEditingLoadout)
			Next = ERoomPage::Prepare;
		else if (PS->RespawnAt > 0)
			Next = ERoomPage::Death;
	}
	if (bConfirmLeave)
		Next = ERoomPage::Leave;
	if (Next != Page)
	{
		const auto Before = Page;
		Page = Next;
		if (Page == ERoomPage::Prepare && Before != ERoomPage::Leave)
			Draft = PS && (PS->bRoomReady || PS->RespawnAt > 0) ? PS->Loadout : Directory()->LastLoadout;
		if (Page == ERoomPage::Hidden)
		{
			SetVisibility(ESlateVisibility::Collapsed);
			PC->SetInputMode(FInputModeGameOnly());
			PC->bShowMouseCursor = false;
			if (PC->GetPawn())
				PC->SetViewTarget(PC->GetPawn());
		}
		else
		{
			SetVisibility(ESlateVisibility::Visible);
			FInputModeGameAndUI Input;
			Input.SetHideCursorDuringCapture(false);
			PC->SetInputMode(Input);
			PC->bShowMouseCursor = true;
			Refresh();
		}
	}
	if (Page == ERoomPage::Home || Page == ERoomPage::Prepare || Page == ERoomPage::Search)
	{
		if (!Portrait)
			Portrait = GetWorld()->SpawnActor<ARoomPortrait>();
		if (Portrait)
		{
			Portrait->SetStage(Menu, Menu ? Directory()->LastLoadout : Draft);
			if (PC->GetViewTarget() != Portrait)
				PC->SetViewTarget(Portrait);
		}
	}
	else if (Portrait && Page != ERoomPage::Leave)
	{
		Portrait->Destroy();
		Portrait = nullptr;
		if (PC->GetPawn())
			PC->SetViewTarget(PC->GetPawn());
	}
	if (Page == ERoomPage::Search && Directory()->Revision != DrawnRevision)
		Refresh();
	if (Page == ERoomPage::Results && GS && ResultsRevision != GS->StandingsRevision)
		Refresh();
	return Page != ERoomPage::Hidden;
}

void URoomScreen::Refresh()
{
	if (Body.IsValid())
		Body->SetContent(Build());
	DrawnRevision = Directory()->Revision;
}

FString URoomScreen::MatchInfo() const
{
	const auto *GS = GetWorld()->GetGameState<ATPSCPPGameState>();
	if (!GS)
		return {};
	if (GS->IsMatchInProgress())
	{
		const int32 Remaining = FMath::CeilToInt(Controller()->GetMatchRemainingTime());
		return FString::Printf(TEXT("领先 %d 杀    ·    %02d:%02d"), GS->TopKills, Remaining / 60, Remaining % 60);
	}
	if (GS->ReadyDeadline > 0)
		return FString::Printf(TEXT("%d 秒后开局"),
		                       FMath::Max(0, FMath::CeilToInt(GS->ReadyDeadline - Controller()->GetServerTime())));
	if (GS->bOpponentLeft)
		return TEXT("对手已离开，正在等待玩家");
	return GS->RoomKind == ERoomKind::Private ? TEXT("私人房间 · 等待全员就绪") : TEXT("公开房间 · 正在等待对手");
}

TSharedRef<SWidget> URoomScreen::Build()
{
	auto Overlay = SNew(SOverlay);
	if (Page == ERoomPage::Home)
	{
		auto Column = SNew(SVerticalBox);
		Line(Column, Label(TEXT("自由死斗"), 44));
		auto Actions = SNew(SHorizontalBox);
		auto Lines = SNew(SVerticalBox);
		for (int32 I = 0; I < 3; ++I)
			Lines->AddSlot().AutoHeight().Padding(0, 2)[SNew(SBox).WidthOverride(18).HeightOverride(
			    2)[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Ink)]];
		Actions->AddSlot().AutoWidth().Padding(
		    0, 0, 6, 0)[SNew(SButton)
		                    .ToolTipText(FText::FromString(TEXT("详情 · 房间搜索")))
		                    .ButtonStyle(FCoreStyle::Get(), "NoBorder")
		                    .ContentPadding(0)
		                    .OnClicked_Lambda([this]() {
			                    bSearchPage = true;
			                    Directory()->Browse();
			                    return FReply::Handled();
		                    })[SNew(SBorder).BorderImage(&Glass).VAlign(VAlign_Center).Padding(FMargin(14, 8))[Lines]]];
		Actions->AddSlot().FillWidth(1)[Button(TEXT("开始游戏"), [this]() { Directory()->QuickMatch(); }, true)];
		Line(Column, Actions, 12);
		auto StatusLine = Live([this]() { return Directory()->Status; });
		StatusLine->SetVisibility(TAttribute<EVisibility>::CreateLambda(
		    [this]() { return Directory()->Status.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; }));
		Line(Column, StatusLine);
		auto Cancel = Button(TEXT("取消匹配"), [this]() { Directory()->Cancel(); });
		Cancel->SetVisibility(TAttribute<EVisibility>::CreateLambda(
		    [this]() { return Directory()->Busy() ? EVisibility::Visible : EVisibility::Collapsed; }));
		Line(Column, Cancel);
		Overlay->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(45)[Panel(Column, 430)];
	}
	else if (Page == ERoomPage::Prepare)
		return Preparation();
	else if (Page == ERoomPage::Search)
		Overlay->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(35)[RoomList()];
	else if (Page == ERoomPage::Results)
	{
		auto Column = SNew(SVerticalBox);
		Line(Column, Label(TEXT("对局结算"), 32));
		Line(Column, Scoreboard());
		Line(Column, Live([this]() {
			     return FString::Printf(TEXT("%d 秒后返回准备"),
			                            FMath::CeilToInt(Controller()->GetPostMatchRemainingTime()));
		     }));
		Line(Column, Button(TEXT("返回准备"), [this]() { bReturned = true; }, true));
		Overlay->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)[Panel(Column, 430)];
	}
	else if (Page == ERoomPage::Death)
	{
		auto Column = SNew(SVerticalBox);
		Line(Column, Live([this]() {
			     auto *PS = Controller()->GetPlayerState<ATPSCPPPlayerState>();
			     return FString::Printf(
			         TEXT("%d 秒后重生"),
			         PS ? FMath::Max(0, FMath::CeilToInt(PS->RespawnAt - Controller()->GetServerTime())) : 0);
		     }));
		Line(Column, Button(TEXT("调整出战配置"), [this]() { Controller()->EditRoomLoadout(true, Draft); }));
		Overlay->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(22)[Panel(Column, 280)];
	}
	else if (Page == ERoomPage::Leave)
	{
		auto Column = SNew(SVerticalBox);
		Line(Column, Label(Controller()->HasAuthority() ? TEXT("离开将关闭房间") : TEXT("离开当前房间？"), 24));
		Line(Column, Button(TEXT("继续游戏"), [this]() { bConfirmLeave = false; }, true));
		Line(Column, Button(TEXT("确认离开"), [this]() { NotifyLeave(); }));
		Overlay->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)[Panel(Column, 330)];
	}
	return Overlay;
}

TSharedRef<SWidget> URoomScreen::RoomList()
{
	auto Column = SNew(SVerticalBox);
	Line(Column, Label(TEXT("房间搜索"), 30));
	auto Actions = SNew(SHorizontalBox);
	Actions->AddSlot().AutoWidth()[Button(TEXT("刷新"), [this]() { Directory()->Browse(); })];
	Actions->AddSlot().AutoWidth()[Button(TEXT("创建公开房"), [this]() { Directory()->Create(false); })];
	Actions->AddSlot().AutoWidth()[Button(TEXT("创建私人房"), [this]() { Directory()->Create(true); })];
	Line(Column, Actions);
	auto CodeRow = SNew(SHorizontalBox);
	CodeRow->AddSlot().FillWidth(
	    1)[SAssignNew(Code, SEditableTextBox).HintText(FText::FromString(TEXT("输入完整房间号")))];
	CodeRow->AddSlot()
	    .AutoWidth()[Button(TEXT("按号加入"), [this]() { Directory()->Browse(Code->GetText().ToString()); })];
	Line(Column, CodeRow);
	auto List = SNew(SScrollBox);
	for (int32 I = 0; I < Directory()->Rooms.Num(); ++I)
	{
		const auto &Room = Directory()->Rooms[I];
		const int32 Max = Room.Session.SessionSettings.NumPublicConnections;
		const FString Phase = URoomDirectory::Phase(Room);
		const FString Caption = FString::Printf(TEXT("%s    %d/%d    %s    %d ms"), *Room.Session.OwningUserName,
		                                        Max - Room.Session.NumOpenPublicConnections, Max,
		                                        Phase == TEXT("Playing")   ? TEXT("对战中")
		                                        : Phase == TEXT("Results") ? TEXT("结算中")
		                                                                   : TEXT("准备中"),
		                                        Room.PingInMs);
		List->AddSlot()[Button(Caption, [this, I]() { Directory()->Join(I); })];
	}
	Line(Column, SNew(SBox).MaxDesiredHeight(235)[List]);
	Line(Column, Live([this]() { return Directory()->Status; }));
	Line(Column, Button(TEXT("返回主界面"), [this]() {
		     Directory()->Cancel();
		     bSearchPage = false;
	     }));
	return Panel(Column, 515);
}

TSharedRef<SWidget> URoomScreen::Scoreboard()
{
	auto Column = SNew(SVerticalBox);
	Line(Column, Label(TEXT("名次     玩家                        击杀 / 死亡"), 16, Aqua));
	const auto *GS = GetWorld()->GetGameState<ATPSCPPGameState>();
	if (!GS)
		return Column;
	ResultsRevision = GS->StandingsRevision;
	int32 Rank = 0;
	for (int32 I = 0; I < GS->Standings.Num(); ++I)
	{
		const auto &Entry = GS->Standings[I];
		if (!I || Entry.Kills != GS->Standings[I - 1].Kills)
			Rank = I + 1;
		Line(Column, Label(FString::Printf(TEXT("%d.    %s       %d / %d"), Rank, *Entry.PlayerName, Entry.Kills,
		                                   Entry.Deaths)));
	}
	return Column;
}

TSharedRef<SWidget> URoomScreen::Preparation()
{
	auto Overlay = SNew(SOverlay);
	const auto *Rules = GetDefault<URoomRules>();
	const auto CanEdit = TAttribute<bool>::CreateLambda([this]() {
		const auto* Game = GetWorld()->GetGameState<ATPSCPPGameState>();
		const auto* State = Controller()->GetPlayerState<ATPSCPPPlayerState>();
		return State && Game && (!State->bRoomReady || Game->GetMatchState() != MatchState::WaitingToStart);
	});
	auto Left = SNew(SVerticalBox).IsEnabled(CanEdit);
	Line(Left, Label(TEXT("选择角色"), 24));
	for (int32 I = 0; I < Rules->Characters.Num(); ++I)
		Line(Left, Button(
		               Rules->Characters[I].Label,
		               [this, I]() {
			               Draft.Character = I;
			               Refresh();
		               },
		               Draft.Character == I));
	Overlay->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(24)[Panel(Left, 220)];
	auto Right = SNew(SVerticalBox).IsEnabled(CanEdit);
	Line(Right, Label(TEXT("装备配置"), 24));
	auto AddEquipmentSlot = [&](const FString &Name, const auto &Entries, int32 &Selected, bool Optional) {
		Line(Right, Label(Name, 15, Aqua));
		const FString Value = Entries.IsValidIndex(Selected) ? Entries[Selected].Label : TEXT("未装备");
		auto *Id = &Selected;
		const int32 Count = Entries.Num();
		Line(Right, Button(Value, [this, Id, Count, Optional]() {
			     if (!Count)
				     return;
			     *Id = (*Id + 1 >= Count) ? (Optional ? INDEX_NONE : 0) : *Id + 1;
			     Refresh();
		     }));
	};
	AddEquipmentSlot(TEXT("主武器"), Rules->Primaries, Draft.Primary, false);
	AddEquipmentSlot(TEXT("副武器"), Rules->Secondaries, Draft.Secondary, false);
	AddEquipmentSlot(TEXT("投掷物"), Rules->Throwables, Draft.Throwable, true);
	if (Rules->Characters.IsValidIndex(Draft.Character))
	{
		const auto &Character = Rules->Characters[Draft.Character];
		Line(Right, Label(TEXT("专属技能"), 15, Aqua));
		for (const FRoomSkill *Skill : {&Character.SkillOne, &Character.SkillTwo})
			Line(Right, Label(Skill->Label.IsEmpty() ? TEXT("未配置") : Skill->Label, 16));
	}
	Overlay->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(24)[Panel(Right, 300)];
	Overlay->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(14)[Panel(Label(TEXT("作战准备"), 26), 170)];
	auto Bottom = SNew(SVerticalBox);
	Line(Bottom, Live([this]() { return MatchInfo(); }));
	auto *GS = GetWorld()->GetGameState<ATPSCPPGameState>();
	const auto *PS = Controller()->GetPlayerState<ATPSCPPPlayerState>();
	if (GS && PS)
	{
		auto ReadyButton = SNew(SButton)
		                       .ButtonStyle(FCoreStyle::Get(), "NoBorder")
		                       .OnClicked_Lambda([this]() {
			                       auto *State = Controller()->GetPlayerState<ATPSCPPPlayerState>();
			                       if (!State)
				                       return FReply::Handled();
			                       if (State->bEditingLoadout)
				                       Controller()->EditRoomLoadout(false, Draft);
			                       else
				                       Controller()->SubmitRoomReady(!State->bRoomReady, Draft);
			                       Directory()->LastLoadout = Draft;
			                       return FReply::Handled();
		                       })
		                           [SNew(SBorder).BorderImage(&Accent).Padding(12)[Live(
		                               [this]() {
			                               auto *State = Controller()->GetPlayerState<ATPSCPPPlayerState>();
			                               auto *Game = GetWorld()->GetGameState<ATPSCPPGameState>();
			                               if (!State || !Game || Game->GetMatchState() == MatchState::WaitingPostMatch)
				                               return FString(TEXT("等待本局结算"));
			                               if (State->bEditingLoadout)
				                               return FString(TEXT("确认并重生"));
			                               if (Game->IsMatchInProgress())
				                               return FString(TEXT("加入战斗"));
			                               return FString(State->bRoomReady ? TEXT("取消准备") : TEXT("准备就绪"));
		                               },
		                               20)]];
		Line(Bottom, ReadyButton);
	}
	Overlay->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(12)[Panel(Bottom, 290)];
	auto Members = SNew(SVerticalBox);
	Line(Members, SNew(SButton).OnClicked_Lambda([this]() {
		bShowMembers = !bShowMembers;
		Refresh();
		return FReply::Handled();
	})[Live([this]() {
		const auto *Game = GetWorld()->GetGameState<ATPSCPPGameState>();
		int32 Ready = 0, Total = 0;
		if (Game)
			for (const auto &Member : Game->PlayerArray)
				if (const auto *State = Cast<ATPSCPPPlayerState>(Member))
				{
					++Total;
					if (State->bRoomReady)
						++Ready;
				}
		return FString::Printf(TEXT("房间成员   %d / %d 就绪"), Ready, Total);
	})]);
	if (bShowMembers && GS)
	{
		Line(Members, Live([this]() {
			     const auto *Game = GetWorld()->GetGameState<ATPSCPPGameState>();
			     FString Names;
			     if (Game)
				     for (const auto &Member : Game->PlayerArray)
					     if (auto *S = Cast<ATPSCPPPlayerState>(Member))
						     Names += S->GetPlayerName() + (S->bRoomReady ? TEXT("　已就绪\n") : TEXT("　准备中\n"));
			     return Names.TrimEnd();
		     }));
		Line(Members, Label(GS->RoomCode, 15, Aqua));
		Line(Members, Button(TEXT("复制房间号"), [this]() {
			     if (auto *G = GetWorld()->GetGameState<ATPSCPPGameState>())
				     FPlatformApplicationMisc::ClipboardCopy(*G->RoomCode);
		     }));
		Line(Members, Button(TEXT("邀请 Steam 好友"), [this]() { Directory()->Invite(); }));
		Line(Members, Button(TEXT("离开房间"), [this]() { bConfirmLeave = true; }));
	}
	Overlay->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(20)[Panel(Members, 210)];
	return Overlay;
}
