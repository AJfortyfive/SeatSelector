// SeatSelector menus, client side. Look at a vehicle you stand next to (or sit in one) and press the seat key
// (vanilla "Vehicle" keybind tab, default Y). The server's MenuStyle picks the menu (0 = scroll, 1 = list):
//  - scroll: a prompt in vanilla's action-prompt style at vanilla's spot, ONE seat at a time; the mouse wheel (vanilla's
//    next / previous action inputs) scrolls through the seats you can take right now, the seat key again takes it.
//  - list: every seat in a list with its state and numbered markers on the vehicle; click one.
// SeatsShown 0 (closest) leaves out the seats whose door you are not at (outside only). AutoOpenDoors makes a seat behind a
// closed door pickable when vanilla's open-door action could open it; picking it opens the door, then gets in.
// Event driven: work happens on the key press, wheel steps and clicks only; no Update, nothing per frame. The keys are
// LocalPress checks in the mission's OnUpdate (SeatSelMission.c). A pick re-checks its seat first.

enum SeatSelState
{
	FREE,
	OPENDOOR,		// free once its closed door is opened (AutoOpenDoors)
	TAKEN,
	YOU,
	DOOR,
	BLOCKED,
	HANDS,
	STANCE,
	NOREACH,
	NOENTRY,
	UNAVAILABLE,
	PATH
}

enum SeatSelRole
{
	DRIVER,
	CODRIVER,
	GUNNER,
	PASSENGER
}

class SeatSelMenuBase extends UIScriptedMenu
{
	const string SEATSEL_DIR = "SeatSelector/data/";

	protected Transport m_SeatSelVeh;
	protected bool m_SeatSelInside;			// seated in m_SeatSelVeh: switch seats, no markers
	protected bool m_SeatSelAir;			// pilot / co-pilot names
	protected ref TIntArray m_SeatSelComp;	// crew index -> action component (-1 = none found)
	protected ref TIntArray m_SeatSelRole;	// crew index -> SeatSelRole
	protected ref TIntArray m_SeatSelState;	// crew index -> SeatSelState, as last checked

	void SeatSel_Set(Transport seatSelVeh, bool seatSelInside)
	{
		m_SeatSelVeh = seatSelVeh;
		m_SeatSelInside = seatSelInside;
	}

	//! the seat key while the menu is open (scroll: take the shown seat; list: close)
	void SeatSel_KeyPress()
	{
		Close();
	}

	//! a mouse wheel step while the menu is open (scroll only)
	void SeatSel_Step(int seatSelDir)
	{
	}

	//! the vehicle the menu opens for: the one the player sits in, else the one looked at, else the nearest in reach
	static Transport SeatSel_PickVehicle(PlayerBase seatSelPl)
	{
		HumanCommandVehicle seatSelHcv = seatSelPl.GetCommand_Vehicle();
		if (seatSelHcv)
			return seatSelHcv.GetTransport();

		vector seatSelFrom = GetGame().GetCurrentCameraPosition();
		vector seatSelTo = seatSelFrom + GetGame().GetCurrentCameraDirection() * 15.0;
		vector seatSelHit;
		vector seatSelHitDir;
		int seatSelHitComp;
		set<Object> seatSelHits = new set<Object>;
		if (DayZPhysics.RaycastRV(seatSelFrom, seatSelTo, seatSelHit, seatSelHitDir, seatSelHitComp, seatSelHits, null, seatSelPl, true, false, ObjIntersectView, 0.15))
		{
			foreach (Object seatSelHitObj : seatSelHits)
			{
				Transport seatSelLooked = SeatSel_AsVehicle(seatSelHitObj);
				if (seatSelLooked && ActionSeatSelGetIn.SeatSel_InReach(seatSelPl, seatSelLooked))
					return seatSelLooked;
			}
		}

		// not looking at one in reach: the nearest vehicle whose hull is in reach
		array<Object> seatSelNear = new array<Object>;
		GetGame().GetObjectsAtPosition(seatSelPl.GetPosition(), 20.0, seatSelNear, null);
		Transport seatSelBest;
		float seatSelBestD = 1000000.0;
		foreach (Object seatSelObj : seatSelNear)
		{
			Transport seatSelCand = Transport.Cast(seatSelObj);
			if (!seatSelCand || seatSelCand.CrewSize() <= 0 || !ActionSeatSelGetIn.SeatSel_InReach(seatSelPl, seatSelCand))
				continue;
			float seatSelD = vector.DistanceSq(seatSelPl.GetPosition(), seatSelCand.GetPosition());
			if (seatSelD < seatSelBestD)
			{
				seatSelBestD = seatSelD;
				seatSelBest = seatSelCand;
			}
		}
		return seatSelBest;
	}

	//! a raycast hit -> its vehicle (doors and other attachments hit first resolve to the vehicle they hang on)
	static Transport SeatSel_AsVehicle(Object seatSelObj)
	{
		Transport seatSelVeh = Transport.Cast(seatSelObj);
		if (seatSelVeh)
			return seatSelVeh;
		EntityAI seatSelEnt = EntityAI.Cast(seatSelObj);
		if (seatSelEnt)
			return Transport.Cast(seatSelEnt.GetHierarchyRoot());
		return null;
	}

	//! pilot / co-pilot instead of driver / passenger: RFFS helis (found by name, no dependency) and aircraft whose
	//! vehicle type says so
	static bool SeatSel_IsAircraft(Transport seatSelVeh)
	{
		typename seatSelRffs = String("RFFSHeli_base").ToType();
		if (seatSelRffs && seatSelVeh.IsInherited(seatSelRffs))
			return true;
		string seatSelType = seatSelVeh.GetVehicleType();
		return seatSelType.Contains("Heli") || seatSelType.Contains("Plane") || seatSelType.Contains("Jet");
	}

	override void OnHide()
	{
		super.OnHide();
		GetGame().GetMission().RemoveActiveInputExcludes({"menu"}, true);
	}

	// ---------------------------------------------------------------- seats

	//! crew index -> its action component (the part vanilla's "Get in" is aimed at) + role. The component comes from
	//! the seat's actionSel in the config Crew classes, via the view geometry (the LOD action targets use), then the
	//! fire geometry; selections named seat_* fill any gap. Engine-given component indices only, never guessed ones.
	protected void SeatSel_MapSeats()
	{
		int seatSelN = m_SeatSelVeh.CrewSize();
		m_SeatSelComp = new TIntArray;
		m_SeatSelRole = new TIntArray;
		m_SeatSelState = new TIntArray;
		for (int seatSelI = 0; seatSelI < seatSelN; seatSelI++)
		{
			m_SeatSelComp.Insert(-1);
			m_SeatSelRole.Insert(SeatSelRole.PASSENGER);
			m_SeatSelState.Insert(SeatSelState.UNAVAILABLE);
		}

		TStringArray seatSelSels = new TStringArray;
		TStringArray seatSelClasses = new TStringArray;
		string seatSelCfg = "CfgVehicles " + m_SeatSelVeh.GetType() + " Crew";
		int seatSelKids = GetGame().ConfigGetChildrenCount(seatSelCfg);
		for (int seatSelK = 0; seatSelK < seatSelKids; seatSelK++)
		{
			string seatSelKid;
			GetGame().ConfigGetChildName(seatSelCfg, seatSelK, seatSelKid);
			string seatSelSel = GetGame().ConfigGetTextOut(seatSelCfg + " " + seatSelKid + " actionSel");
			if (seatSelSel != "" && seatSelSels.Find(seatSelSel) < 0)
			{
				seatSelSels.Insert(seatSelSel);
				seatSelClasses.Insert(seatSelKid);
			}
		}
		TStringArray seatSelAll = new TStringArray;
		m_SeatSelVeh.GetSelectionList(seatSelAll);
		foreach (string seatSelName : seatSelAll)
		{
			string seatSelLow = seatSelName;
			seatSelLow.ToLower();
			if (seatSelLow.IndexOf("seat_") == 0 && seatSelSels.Find(seatSelName) < 0)
			{
				seatSelSels.Insert(seatSelName);
				seatSelClasses.Insert("");
			}
		}

		SeatSel_MapLod(m_SeatSelVeh.GetViewGeometryLevel(), seatSelSels, seatSelClasses);
		if (m_SeatSelComp.Find(-1) >= 0)
			SeatSel_MapLod(m_SeatSelVeh.GetFireGeometryLevel(), seatSelSels, seatSelClasses);

	}

	protected void SeatSel_MapLod(int seatSelLod, TStringArray seatSelSels, TStringArray seatSelClasses)
	{
		if (seatSelLod < 0)
			return;
		int seatSelN = m_SeatSelComp.Count();
		TIntArray seatSelComps = new TIntArray;
		for (int seatSelS = 0; seatSelS < seatSelSels.Count(); seatSelS++)
		{
			seatSelComps.Clear();
			m_SeatSelVeh.GetActionComponentsForSelectionName(seatSelLod, seatSelSels[seatSelS], seatSelComps);
			foreach (int seatSelComp : seatSelComps)
			{
				int seatSelCrew = m_SeatSelVeh.CrewPositionIndex(seatSelComp);
				if (seatSelCrew < 0 || seatSelCrew >= seatSelN || m_SeatSelComp[seatSelCrew] >= 0)
					continue;
				m_SeatSelComp[seatSelCrew] = seatSelComp;
				m_SeatSelRole[seatSelCrew] = SeatSel_RoleOf(seatSelCrew, seatSelClasses[seatSelS], seatSelSels[seatSelS]);
			}
		}
	}

	protected int SeatSel_RoleOf(int seatSelIdx, string seatSelClass, string seatSelSel)
	{
		string seatSelKey = seatSelClass + " " + seatSelSel;
		seatSelKey.ToLower();
		if (seatSelKey.Contains("codriver") || seatSelKey.Contains("copilot"))
			return SeatSelRole.CODRIVER;
		if (seatSelIdx == 0 || seatSelKey.Contains("driver") || seatSelKey.Contains("pilot"))
			return SeatSelRole.DRIVER;
		if (seatSelKey.Contains("gunner") || seatSelKey.Contains("turret"))
			return SeatSelRole.GUNNER;
		return SeatSelRole.PASSENGER;
	}

	protected string SeatSel_Label(int seatSelIdx)
	{
		string seatSelRole;
		switch (m_SeatSelRole[seatSelIdx])
		{
			case SeatSelRole.DRIVER:
				if (m_SeatSelAir)
					seatSelRole = "Pilot";
				else
					seatSelRole = "Driver";
				break;
			case SeatSelRole.CODRIVER:
				if (m_SeatSelAir)
					seatSelRole = "Co-pilot";
				else
					seatSelRole = "Passenger";
				break;
			case SeatSelRole.GUNNER:
				seatSelRole = "Gunner";
				break;
			default:
				seatSelRole = "Passenger";
		}
		vector seatSelMat[4];
		m_SeatSelVeh.CrewTransform(seatSelIdx, seatSelMat);
		float seatSelX = seatSelMat[3][0];
		if (seatSelX < -0.25)
			return seatSelRole + " (left)";
		if (seatSelX > 0.25)
			return seatSelRole + " (right)";
		return seatSelRole;
	}

	protected ActionBase SeatSel_Action()
	{
		if (m_SeatSelInside)
			return ActionManagerBase.GetAction(ActionSeatSelSwitch);
		return ActionManagerBase.GetAction(ActionSeatSelGetIn);
	}

	protected ActionTarget SeatSel_Target(int seatSelIdx)
	{
		vector seatSelPos;
		vector seatSelDir;
		m_SeatSelVeh.CrewEntryWS(seatSelIdx, seatSelPos, seatSelDir);
		return new ActionTarget(m_SeatSelVeh, null, m_SeatSelComp[seatSelIdx], seatSelPos, 0);
	}

	//! what the seat shows. FREE = the action's own Can() says yes (exactly what the server will check). OPENDOOR = only
	//! its closed door is in the way and vanilla's open-door action could open it. The rest only name the likely reason.
	protected int SeatSel_StateOf(PlayerBase seatSelPl, int seatSelIdx)
	{
		Human seatSelCrew = m_SeatSelVeh.CrewMember(seatSelIdx);
		if (seatSelCrew)
		{
			if (seatSelCrew == seatSelPl)
				return SeatSelState.YOU;
			return SeatSelState.TAKEN;
		}
		if (m_SeatSelComp[seatSelIdx] < 0)
			return SeatSelState.NOENTRY;
		ItemBase seatSelHands = seatSelPl.GetItemInHands();
		ActionBase seatSelAct = SeatSel_Action();
		if (seatSelAct && seatSelAct.Can(seatSelPl, SeatSel_Target(seatSelIdx), seatSelHands))
			return SeatSelState.FREE;
		if (m_SeatSelInside)
		{
			if (!m_SeatSelVeh.CanReachSeatFromSeat(m_SeatSelVeh.CrewMemberIndex(seatSelPl), seatSelIdx))
				return SeatSelState.NOREACH;
			return SeatSelState.UNAVAILABLE;
		}
		if (seatSelHands && seatSelHands.IsHeavyBehaviour())
			return SeatSelState.HANDS;
		if (seatSelPl.IsPlayerInStance(DayZPlayerConstants.STANCEMASK_PRONE))
			return SeatSelState.STANCE;
		if (!ActionSeatSelGetIn.SeatSel_InReach(seatSelPl, m_SeatSelVeh) || !ActionSeatSelGetIn.SeatSel_AtDoor(seatSelPl, m_SeatSelVeh, m_SeatSelComp[seatSelIdx]))
			return SeatSelState.NOREACH;
		if (!m_SeatSelVeh.IsAreaAtDoorFreeDiag(seatSelIdx))
			return SeatSelState.BLOCKED;
		if (!ActionSeatSelGetIn.SeatSel_PathClear(seatSelPl, m_SeatSelVeh, seatSelIdx))
			return SeatSelState.PATH;
		if (!m_SeatSelVeh.CrewCanGetThrough(seatSelIdx))
		{
			if (SeatSelSettings.AutoOpensDoors())
			{
				ActionTarget seatSelDoorTgt = ActionSeatSelOpenDoor.SeatSel_DoorTarget(m_SeatSelVeh, seatSelIdx);
				ActionBase seatSelOpen = ActionManagerBase.GetAction(ActionSeatSelOpenDoor);
				if (seatSelDoorTgt && seatSelOpen && seatSelOpen.Can(seatSelPl, seatSelDoorTgt, seatSelHands))
					return SeatSelState.OPENDOOR;
			}
			return SeatSelState.DOOR;
		}
		return SeatSelState.UNAVAILABLE;
	}

	static bool SeatSel_Available(int seatSelState)
	{
		return seatSelState == SeatSelState.FREE || seatSelState == SeatSelState.OPENDOOR;
	}

	//! SeatsShown 0 (closest): seats whose door you are not at are left out (outside only)
	protected bool SeatSel_Hidden(int seatSelState)
	{
		return !m_SeatSelInside && !SeatSelSettings.ShowsAllSeats() && seatSelState == SeatSelState.NOREACH;
	}

	protected string SeatSel_WhyText(int seatSelState)
	{
		switch (seatSelState)
		{
			case SeatSelState.TAKEN:
				return "someone is sitting there";
			case SeatSelState.YOU:
				return "that's your seat";
			case SeatSelState.DOOR:
				if (SeatSelSettings.AutoOpensDoors())
					return "its door is shut and can't be opened from here";
				return "open its door first";
			case SeatSelState.BLOCKED:
				return "something is in the way at its door";
			case SeatSelState.HANDS:
				return "put down what's in your hands";
			case SeatSelState.STANCE:
				return "stand up or crouch first";
			case SeatSelState.NOREACH:
				if (m_SeatSelInside)
					return "can't reach it from your seat";
				return "walk over to its door";
			case SeatSelState.NOENTRY:
				return "this seat has no entry point";
			case SeatSelState.PATH:
				return "a wall or something solid is between you and its door";
		}
		return "not available right now";
	}

	//! distance to a seat: its door from outside, the seat itself when seated
	protected float SeatSel_DistSq(PlayerBase seatSelPl, int seatSelIdx)
	{
		vector seatSelPos;
		if (m_SeatSelInside)
		{
			vector seatSelMat[4];
			m_SeatSelVeh.CrewTransformWS(seatSelIdx, seatSelMat);
			seatSelPos = seatSelMat[3];
		}
		else
		{
			vector seatSelDir;
			m_SeatSelVeh.CrewEntryWS(seatSelIdx, seatSelPos, seatSelDir);
		}
		return vector.DistanceSq(seatSelPl.GetPosition(), seatSelPos);
	}

	//! take the seat now: re-check it, then start its action (OPENDOOR: the open-door action first; the get-in follows
	//! when it ends, see ActionSeatSelOpenDoor) and close the menu. Returns "" when started, else why not.
	protected string SeatSel_Start(int seatSelIdx)
	{
		PlayerBase seatSelPl = PlayerBase.Cast(GetGame().GetPlayer());
		if (!seatSelPl || !m_SeatSelVeh)
			return "not available right now";
		int seatSelState = SeatSel_StateOf(seatSelPl, seatSelIdx);
		m_SeatSelState[seatSelIdx] = seatSelState;
		if (!SeatSel_Available(seatSelState))
			return SeatSel_Label(seatSelIdx) + ": " + SeatSel_WhyText(seatSelState);
		ActionManagerClient seatSelAm = ActionManagerClient.Cast(seatSelPl.GetActionManager());
		if (!seatSelAm || seatSelAm.GetRunningAction())
			return "Busy - finish what you are doing first";
		ItemBase seatSelItem = seatSelPl.GetItemInHands();
		if (seatSelState == SeatSelState.OPENDOOR)
		{
			ActionTarget seatSelDoorTgt = ActionSeatSelOpenDoor.SeatSel_DoorTarget(m_SeatSelVeh, seatSelIdx);
			ActionBase seatSelOpen = ActionManagerBase.GetAction(ActionSeatSelOpenDoor);
			if (!seatSelDoorTgt || !seatSelOpen)
				return SeatSel_Label(seatSelIdx) + ": " + SeatSel_WhyText(SeatSelState.DOOR);
			ActionSeatSelOpenDoor.s_SeatSelNextVeh = m_SeatSelVeh;
			ActionSeatSelOpenDoor.s_SeatSelNextComp = m_SeatSelComp[seatSelIdx];
			Close();
			seatSelAm.PerformActionStart(seatSelOpen, seatSelDoorTgt, seatSelItem);
			return "";
		}
		ActionBase seatSelAct = SeatSel_Action();
		ActionTarget seatSelTgt = SeatSel_Target(seatSelIdx);
		Close();
		seatSelAm.PerformActionStart(seatSelAct, seatSelTgt, seatSelItem);
		return "";
	}
};

// =================================================================================================== scroll style

//! one seat at a time in vanilla's action-prompt look: vehicle name, "[Y] Get in: <seat>", up / down arrows and "n/m"
//! when there is more than one to pick from, a dot on the vehicle where the shown seat is
class SeatSelScrollMenu extends SeatSelMenuBase
{
	protected int m_SeatSelSel = -1;		// crew index of the seat shown, -1 = none available
	protected Widget m_SeatSelPrompt;
	protected Widget m_SeatSelArrows;
	protected Widget m_SeatSelKey;
	protected Widget m_SeatSelMarker;
	protected Widget m_SeatSelBg;			// vanilla's prompt box (style ActionWidget)
	protected float m_SeatSelBgW;
	protected float m_SeatSelBgH;
	protected TextWidget m_SeatSelTitle;
	protected TextWidget m_SeatSelCount;
	protected TextWidget m_SeatSelKeyText;
	protected TextWidget m_SeatSelSeat;
	protected TextWidget m_SeatSelNote;

	override Widget Init()
	{
		layoutRoot = GetGame().GetWorkspace().CreateWidgets(SEATSEL_DIR + "seatsel_prompt.layout");
		m_SeatSelPrompt = layoutRoot.FindAnyWidget("SeatSelPrompt");
		m_SeatSelArrows = layoutRoot.FindAnyWidget("SeatSelArrows");
		m_SeatSelKey = layoutRoot.FindAnyWidget("SeatSelKey");
		m_SeatSelMarker = layoutRoot.FindAnyWidget("SeatSelMarker");
		m_SeatSelBg = layoutRoot.FindAnyWidget("SeatSelBg");
		m_SeatSelTitle = TextWidget.Cast(layoutRoot.FindAnyWidget("SeatSelTitle"));
		m_SeatSelCount = TextWidget.Cast(layoutRoot.FindAnyWidget("SeatSelCount"));
		m_SeatSelKeyText = TextWidget.Cast(layoutRoot.FindAnyWidget("SeatSelKeyText"));
		m_SeatSelSeat = TextWidget.Cast(layoutRoot.FindAnyWidget("SeatSelSeat"));
		m_SeatSelNote = TextWidget.Cast(layoutRoot.FindAnyWidget("SeatSelNote"));
		return layoutRoot;
	}

	//! no cursor; the HUD steps aside like it does for vanilla's gestures menu, which also hides vanilla's action prompt
	//! (this one sits where that one does)
	override void OnShow()
	{
		super.OnShow();
		GetGame().GetMission().AddActiveInputExcludes({"menu"});
		GetGame().GetUIManager().ShowUICursor(false);
		Hud seatSelHud = GetGame().GetMission().GetHud();
		if (seatSelHud)
			seatSelHud.ShowHudUI(false);
		SeatSel_Build();
	}

	override void OnHide()
	{
		super.OnHide();
		Hud seatSelHud = GetGame().GetMission().GetHud();
		if (seatSelHud)
			seatSelHud.ShowHudUI(true);
	}

	protected void SeatSel_Build()
	{
		if (!m_SeatSelVeh || !layoutRoot)
			return;
		PlayerBase seatSelPl = PlayerBase.Cast(GetGame().GetPlayer());
		if (!seatSelPl)
			return;
		m_SeatSelAir = SeatSel_IsAircraft(m_SeatSelVeh);
		SeatSel_MapSeats();
		int seatSelN = m_SeatSelComp.Count();

		string seatSelTitle = m_SeatSelVeh.GetDisplayName();
		if (seatSelTitle == "")
			seatSelTitle = m_SeatSelVeh.GetType();
		seatSelTitle.ToUpper();		// as vanilla's prompt does (ActionTargetsCursor.SetItemDesc)
		m_SeatSelTitle.SetText(seatSelTitle);
		string seatSelKeyName = InputUtils.GetButtonNameFromInput("UASeatSelMenu", EInputDeviceType.MOUSE_AND_KEYBOARD);
		if (seatSelKeyName != "")
			m_SeatSelKeyText.SetText(seatSelKeyName);

		// vanilla's fixed action-prompt spot: screen centre + 32, 32 (ActionTargetsCursor.BuildFixedCursor)
		int seatSelSW;
		int seatSelSH;
		GetScreenSize(seatSelSW, seatSelSH);
		m_SeatSelPrompt.SetPos(seatSelSW / 2 + 32, seatSelSH / 2 + 32);

		// every seat once; start on the available seat nearest you (outside: nearest door, seated: nearest seat)
		m_SeatSelSel = -1;
		float seatSelBestD = 1000000.0;
		for (int seatSelI = 0; seatSelI < seatSelN; seatSelI++)
		{
			m_SeatSelState[seatSelI] = SeatSel_StateOf(seatSelPl, seatSelI);
			if (!SeatSel_Available(m_SeatSelState[seatSelI]))
				continue;
			float seatSelD = SeatSel_DistSq(seatSelPl, seatSelI);
			if (seatSelD < seatSelBestD)
			{
				seatSelBestD = seatSelD;
				m_SeatSelSel = seatSelI;
			}
		}
		SeatSel_Note("");
		if (m_SeatSelSel < 0)
			SeatSel_Note(SeatSel_NoneWhy(seatSelPl));
		SeatSel_Show();
	}

	//! the grey line under the seat; vanilla's prompt box (SeatSelBg) grows to take it in
	protected void SeatSel_Note(string seatSelText)
	{
		m_SeatSelNote.SetText(seatSelText);
		if (m_SeatSelBgH <= 0)
			m_SeatSelBg.GetSize(m_SeatSelBgW, m_SeatSelBgH);	// the two-row size from the layout, in the widget's own units
		if (seatSelText != "")
			m_SeatSelBg.SetSize(m_SeatSelBgW, m_SeatSelBgH * 1.25);	// 80 -> 100: the note row
		else
			m_SeatSelBg.SetSize(m_SeatSelBgW, m_SeatSelBgH);
	}

	//! nothing available: why, for the nearest seat that is not simply taken
	protected string SeatSel_NoneWhy(PlayerBase seatSelPl)
	{
		int seatSelN = m_SeatSelState.Count();
		int seatSelWhy = -1;
		float seatSelBestD = 1000000.0;
		for (int seatSelI = 0; seatSelI < seatSelN; seatSelI++)
		{
			int seatSelSt = m_SeatSelState[seatSelI];
			if (seatSelSt == SeatSelState.TAKEN || seatSelSt == SeatSelState.YOU || seatSelSt == SeatSelState.NOENTRY)
				continue;
			float seatSelD = SeatSel_DistSq(seatSelPl, seatSelI);
			if (seatSelD < seatSelBestD)
			{
				seatSelBestD = seatSelD;
				seatSelWhy = seatSelI;
			}
		}
		if (seatSelWhy >= 0)
			return SeatSel_Label(seatSelWhy) + ": " + SeatSel_WhyText(m_SeatSelState[seatSelWhy]);
		if (m_SeatSelState.Find(SeatSelState.TAKEN) >= 0)
			return "every seat is taken";
		return "no seat can be entered from here";
	}

	//! paint the shown seat: "n/m" and the scroll arrows only when there is more than one to pick from
	protected void SeatSel_Show()
	{
		int seatSelFree = 0;
		int seatSelAt = 0;
		int seatSelN = m_SeatSelState.Count();
		for (int seatSelI = 0; seatSelI < seatSelN; seatSelI++)
		{
			if (!SeatSel_Available(m_SeatSelState[seatSelI]))
				continue;
			seatSelFree++;
			if (seatSelI == m_SeatSelSel)
				seatSelAt = seatSelFree;
		}
		m_SeatSelArrows.Show(seatSelFree > 1);
		if (seatSelFree > 1)
			m_SeatSelCount.SetText(seatSelAt.ToString() + "/" + seatSelFree.ToString());
		else
			m_SeatSelCount.SetText("");

		if (m_SeatSelSel < 0)
		{
			m_SeatSelKey.Show(false);
			m_SeatSelSeat.SetColor(ARGB(255, 165, 165, 165));
			m_SeatSelSeat.SetText("No free seat");
			m_SeatSelMarker.Show(false);
			return;
		}
		m_SeatSelKey.Show(true);
		m_SeatSelSeat.SetColor(ARGB(255, 255, 255, 255));
		if (m_SeatSelInside)
			m_SeatSelSeat.SetText("Move to: " + SeatSel_Label(m_SeatSelSel));
		else
			m_SeatSelSeat.SetText("Get in: " + SeatSel_Label(m_SeatSelSel));
		SeatSel_PlaceMarker();
	}

	//! the dot on the vehicle where the shown seat is (outside only: seated, the camera moves with the vehicle)
	protected void SeatSel_PlaceMarker()
	{
		m_SeatSelMarker.Show(false);
		if (m_SeatSelInside || m_SeatSelSel < 0)
			return;
		vector seatSelMat[4];
		m_SeatSelVeh.CrewTransformWS(m_SeatSelSel, seatSelMat);
		vector seatSelScr = GetGame().GetScreenPos(seatSelMat[3] + seatSelMat[1] * 0.6);
		int seatSelSW;
		int seatSelSH;
		GetScreenSize(seatSelSW, seatSelSH);
		if (seatSelScr[2] < 0.2 || seatSelScr[0] < 0 || seatSelScr[1] < 0 || seatSelScr[0] > seatSelSW || seatSelScr[1] > seatSelSH)
			return;
		float seatSelMW;
		float seatSelMH;
		m_SeatSelMarker.GetSize(seatSelMW, seatSelMH);
		m_SeatSelMarker.SetPos(seatSelScr[0] - seatSelMW / 2, seatSelScr[1] - seatSelMH / 2);
		m_SeatSelMarker.Show(true);
	}

	//! from the shown seat, the next seat (in seat order, wrapping) that is still available: each candidate is
	//! re-checked, and one that stopped being available drops out with its reason in the note. The shown seat itself
	//! comes last (k = n), so with one seat left the wheel stays on it.
	protected void SeatSel_Seek(PlayerBase seatSelPl, int seatSelDir)
	{
		int seatSelN = m_SeatSelState.Count();
		if (seatSelN <= 0)
			return;
		int seatSelStart = m_SeatSelSel;
		if (seatSelStart < 0)
			seatSelStart = 0;
		m_SeatSelSel = -1;
		for (int seatSelK = 1; seatSelK <= seatSelN; seatSelK++)
		{
			int seatSelIdx = seatSelStart + seatSelDir * seatSelK + seatSelN;	// >= 0: k <= n
			seatSelIdx = seatSelIdx % seatSelN;
			if (!SeatSel_Available(m_SeatSelState[seatSelIdx]))
				continue;
			int seatSelNow = SeatSel_StateOf(seatSelPl, seatSelIdx);
			m_SeatSelState[seatSelIdx] = seatSelNow;
			if (SeatSel_Available(seatSelNow))
			{
				m_SeatSelSel = seatSelIdx;
				return;
			}
			SeatSel_Note(SeatSel_Label(seatSelIdx) + ": " + SeatSel_WhyText(seatSelNow));
		}
	}

	//! mouse wheel (UANextAction = +1, UAPrevAction = -1), from the mission's key check
	override void SeatSel_Step(int seatSelDir)
	{
		PlayerBase seatSelPl = PlayerBase.Cast(GetGame().GetPlayer());
		if (!seatSelPl || !m_SeatSelVeh || m_SeatSelSel < 0)
			return;
		SeatSel_Note("");
		SeatSel_Seek(seatSelPl, seatSelDir);
		if (m_SeatSelSel < 0)
			SeatSel_Note(SeatSel_NoneWhy(seatSelPl));
		SeatSel_Show();
	}

	//! the seat key: take the shown seat. Gone meanwhile: say why and move on to the next one. None: just close.
	override void SeatSel_KeyPress()
	{
		PlayerBase seatSelPl = PlayerBase.Cast(GetGame().GetPlayer());
		if (!seatSelPl || !m_SeatSelVeh || m_SeatSelSel < 0)
		{
			Close();
			return;
		}
		int seatSelIdx = m_SeatSelSel;
		string seatSelWhy = SeatSel_Start(seatSelIdx);
		if (seatSelWhy == "")
			return;
		if (!SeatSel_Available(m_SeatSelState[seatSelIdx]))
			SeatSel_Seek(seatSelPl, 1);		// gone: on to the next available one (or none)
		SeatSel_Note(seatSelWhy);
		SeatSel_Show();
	}
};

// =================================================================================================== list style

//! every seat in a list with its state, numbered markers on the vehicle where the seats are; click a seat
class SeatSelListMenu extends SeatSelMenuBase
{
	const int SEATSEL_ROWS_MAX = 12;		// rows per column; more seats = more columns
	const int SEATSEL_ROW_W = 250;
	const int SEATSEL_ROW_H = 24;
	const int SEATSEL_HEAD_H = 34;			// title strip + gap (layout)
	const int SEATSEL_FOOT_H = 28;			// hint line (layout)
	const int SEATSEL_PAD = 8;
	const int SEATSEL_MARK = 22;			// marker size (layout)

	protected int m_SeatSelHover = -1;
	protected Widget m_SeatSelPanel;
	protected Widget m_SeatSelRows;
	protected TextWidget m_SeatSelTitle;
	protected TextWidget m_SeatSelHint;

	override Widget Init()
	{
		layoutRoot = GetGame().GetWorkspace().CreateWidgets(SEATSEL_DIR + "seatsel_list.layout");
		m_SeatSelPanel = layoutRoot.FindAnyWidget("SeatSelPanel");
		m_SeatSelRows = layoutRoot.FindAnyWidget("SeatSelRows");
		m_SeatSelTitle = TextWidget.Cast(layoutRoot.FindAnyWidget("SeatSelTitle"));
		m_SeatSelHint = TextWidget.Cast(layoutRoot.FindAnyWidget("SeatSelHint"));
		return layoutRoot;
	}

	override void OnShow()
	{
		super.OnShow();
		GetGame().GetMission().AddActiveInputExcludes({"menu"});
		GetGame().GetUIManager().ShowUICursor(true);
		SeatSel_Build();
	}

	override void OnHide()
	{
		super.OnHide();
		GetGame().GetUIManager().ShowUICursor(false);
	}

	//! [bg] colour per state; hover brightens
	protected int SeatSel_BgColour(int seatSelState, bool seatSelHover)
	{
		int seatSelA = 150;
		if (seatSelHover)
			seatSelA = 235;
		switch (seatSelState)
		{
			case SeatSelState.FREE:
			case SeatSelState.OPENDOOR:
				return ARGB(seatSelA, 46, 125, 62);
			case SeatSelState.YOU:
				return ARGB(seatSelA, 44, 88, 140);
			case SeatSelState.TAKEN:
				return ARGB(seatSelA, 64, 64, 64);
			case SeatSelState.DOOR:
			case SeatSelState.BLOCKED:
			case SeatSelState.HANDS:
			case SeatSelState.STANCE:
			case SeatSelState.PATH:
				return ARGB(seatSelA, 160, 106, 28);
			case SeatSelState.NOREACH:
				if (!m_SeatSelInside)
					return ARGB(seatSelA, 160, 106, 28);	// outside: walk to its door
				break;
		}
		return ARGB(seatSelA, 96, 44, 44);
	}

	protected string SeatSel_StateText(int seatSelState)
	{
		switch (seatSelState)
		{
			case SeatSelState.FREE:
				if (m_SeatSelInside)
					return "Move here";
				return "Free";
			case SeatSelState.OPENDOOR:
				return "Free";
			case SeatSelState.TAKEN:
				return "Taken";
			case SeatSelState.YOU:
				return "You";
			case SeatSelState.DOOR:
				return "Door closed";
			case SeatSelState.BLOCKED:
				return "Blocked";
			case SeatSelState.HANDS:
				return "Hands full";
			case SeatSelState.STANCE:
				return "Stand up";
			case SeatSelState.NOREACH:
				if (m_SeatSelInside)
					return "Can't reach";
				return "Too far";
			case SeatSelState.NOENTRY:
				return "No entry";
			case SeatSelState.PATH:
				return "Path blocked";
		}
		return "Unavailable";
	}

	protected void SeatSel_Build()
	{
		if (!m_SeatSelVeh || !layoutRoot)
			return;
		PlayerBase seatSelPl = PlayerBase.Cast(GetGame().GetPlayer());
		if (!seatSelPl)
			return;
		m_SeatSelAir = SeatSel_IsAircraft(m_SeatSelVeh);
		SeatSel_MapSeats();
		int seatSelN = m_SeatSelComp.Count();

		// states first: SeatsShown 0 (closest) leaves out the seats whose door you are not at
		int seatSelShown = 0;
		for (int seatSelI = 0; seatSelI < seatSelN; seatSelI++)
		{
			m_SeatSelState[seatSelI] = SeatSel_StateOf(seatSelPl, seatSelI);
			if (!SeatSel_Hidden(m_SeatSelState[seatSelI]))
				seatSelShown++;
		}

		string seatSelTitle = m_SeatSelVeh.GetDisplayName();
		if (seatSelTitle == "")
			seatSelTitle = m_SeatSelVeh.GetType();
		m_SeatSelTitle.SetText(seatSelTitle + "  -  " + seatSelN.ToString() + " seats");

		int seatSelRowsN = seatSelShown;
		if (seatSelRowsN < 1)
			seatSelRowsN = 1;
		int seatSelCols = (seatSelRowsN + SEATSEL_ROWS_MAX - 1) / SEATSEL_ROWS_MAX;
		int seatSelPerCol = (seatSelRowsN + seatSelCols - 1) / seatSelCols;
		int seatSelSlot = 0;
		for (int seatSelR = 0; seatSelR < seatSelN; seatSelR++)
		{
			if (SeatSel_Hidden(m_SeatSelState[seatSelR]))
				continue;
			Widget seatSelRow = GetGame().GetWorkspace().CreateWidgets(SEATSEL_DIR + "seatsel_row.layout", m_SeatSelRows);
			seatSelRow.SetName("seatSelRow" + seatSelR);
			seatSelRow.SetUserID(1 + seatSelR);
			int seatSelCol = seatSelSlot / seatSelPerCol;
			int seatSelLine = seatSelSlot - seatSelCol * seatSelPerCol;
			seatSelRow.SetPos(seatSelCol * SEATSEL_ROW_W, seatSelLine * SEATSEL_ROW_H);
			TextWidget.Cast(seatSelRow.FindAnyWidget("SeatSelRowNum")).SetText((seatSelR + 1).ToString());
			TextWidget.Cast(seatSelRow.FindAnyWidget("SeatSelRowName")).SetText(SeatSel_Label(seatSelR));
			seatSelSlot++;
		}

		int seatSelW = seatSelCols * SEATSEL_ROW_W;
		int seatSelH = seatSelPerCol * SEATSEL_ROW_H;
		if (seatSelShown == 0)
			seatSelH = 0;
		m_SeatSelRows.SetSize(seatSelW, seatSelH);
		int seatSelPanelW = seatSelW + 2 * SEATSEL_PAD;
		int seatSelPanelH = SEATSEL_HEAD_H + seatSelH + SEATSEL_FOOT_H;
		m_SeatSelPanel.SetSize(seatSelPanelW, seatSelPanelH);
		int seatSelSW;
		int seatSelSH;
		GetScreenSize(seatSelSW, seatSelSH);
		// right of centre, off the vehicle; pulled left if it would not fit
		int seatSelPX = seatSelSW * 62 / 100;
		if (seatSelPX + seatSelPanelW > seatSelSW - 16)
			seatSelPX = seatSelSW - 16 - seatSelPanelW;
		if (seatSelPX < 16)
			seatSelPX = 16;
		int seatSelPY = (seatSelSH - seatSelPanelH) / 2;
		if (seatSelPY < 16)
			seatSelPY = 16;
		m_SeatSelPanel.SetPos(seatSelPX, seatSelPY);

		if (!m_SeatSelInside)
			SeatSel_BuildMarkers(seatSelSW, seatSelSH);

		int seatSelFree = 0;
		for (int seatSelP = 0; seatSelP < seatSelN; seatSelP++)
		{
			if (SeatSel_Available(m_SeatSelState[seatSelP]))
				seatSelFree++;
			SeatSel_Paint(seatSelP);
		}
		if (seatSelShown == 0)
			SeatSel_Hint("Walk up to a door  -  Esc closes");
		else if (seatSelFree == 0)
			SeatSel_Hint("No seat free right now  -  Esc closes");
		else
			SeatSel_Hint("Click a seat  -  Esc closes");
	}

	//! numbered markers where the shown seats are (outside only: seated, the camera moves with the vehicle). The camera
	//! holds still while the menu is open, so one projection at open is enough.
	protected void SeatSel_BuildMarkers(int seatSelSW, int seatSelSH)
	{
		int seatSelN = m_SeatSelComp.Count();
		for (int seatSelI = 0; seatSelI < seatSelN; seatSelI++)
		{
			if (SeatSel_Hidden(m_SeatSelState[seatSelI]))
				continue;
			vector seatSelMat[4];
			m_SeatSelVeh.CrewTransformWS(seatSelI, seatSelMat);
			vector seatSelScr = GetGame().GetScreenPos(seatSelMat[3] + seatSelMat[1] * 0.6);
			if (seatSelScr[2] < 0.2 || seatSelScr[0] < 0 || seatSelScr[1] < 0 || seatSelScr[0] > seatSelSW || seatSelScr[1] > seatSelSH)
				continue;
			Widget seatSelMark = GetGame().GetWorkspace().CreateWidgets(SEATSEL_DIR + "seatsel_marker.layout", layoutRoot);
			seatSelMark.SetName("seatSelMark" + seatSelI);
			seatSelMark.SetUserID(1001 + seatSelI);
			seatSelMark.SetPos(seatSelScr[0] - SEATSEL_MARK / 2, seatSelScr[1] - SEATSEL_MARK / 2);
			TextWidget.Cast(seatSelMark.FindAnyWidget("SeatSelMarkNum")).SetText((seatSelI + 1).ToString());
		}
	}

	protected void SeatSel_Paint(int seatSelIdx)
	{
		int seatSelState = m_SeatSelState[seatSelIdx];
		int seatSelBg = SeatSel_BgColour(seatSelState, seatSelIdx == m_SeatSelHover);
		int seatSelText = ARGB(255, 235, 235, 235);
		if (seatSelState == SeatSelState.TAKEN || seatSelState == SeatSelState.UNAVAILABLE || seatSelState == SeatSelState.NOENTRY)
			seatSelText = ARGB(255, 165, 165, 165);

		Widget seatSelRow = m_SeatSelRows.FindAnyWidget("seatSelRow" + seatSelIdx);
		if (seatSelRow)
		{
			seatSelRow.FindAnyWidget("SeatSelRowBg").SetColor(seatSelBg);
			TextWidget seatSelName = TextWidget.Cast(seatSelRow.FindAnyWidget("SeatSelRowName"));
			TextWidget seatSelStat = TextWidget.Cast(seatSelRow.FindAnyWidget("SeatSelRowState"));
			seatSelName.SetColor(seatSelText);
			seatSelStat.SetColor(seatSelText);
			seatSelStat.SetText(SeatSel_StateText(seatSelState));
		}
		Widget seatSelMark = layoutRoot.FindAnyWidget("seatSelMark" + seatSelIdx);
		if (seatSelMark)
		{
			seatSelMark.FindAnyWidget("SeatSelMarkBg").SetColor(SeatSel_BgColour(seatSelState, true));
			Widget seatSelRing = seatSelMark.FindAnyWidget("SeatSelMarkRing");
			seatSelRing.Show(seatSelIdx == m_SeatSelHover);
		}
	}

	protected void SeatSel_Hint(string seatSelText)
	{
		if (m_SeatSelHint)
			m_SeatSelHint.SetText(seatSelText);
	}

	//! widget -> seat index (rows 1.., markers 1001..), -1 for anything else
	protected int SeatSel_IdxOf(Widget w)
	{
		if (!w || !m_SeatSelComp)
			return -1;
		int seatSelId = w.GetUserID();
		int seatSelIdx = -1;
		if (seatSelId >= 1001)
			seatSelIdx = seatSelId - 1001;
		else if (seatSelId >= 1)
			seatSelIdx = seatSelId - 1;
		if (seatSelIdx >= m_SeatSelComp.Count())
			return -1;
		return seatSelIdx;
	}

	override bool OnClick(Widget w, int x, int y, int button)
	{
		if (button != MouseState.LEFT)
			return false;
		int seatSelIdx = SeatSel_IdxOf(w);
		if (seatSelIdx >= 0)
		{
			string seatSelWhy = SeatSel_Start(seatSelIdx);
			if (seatSelWhy != "")
			{
				SeatSel_Paint(seatSelIdx);
				SeatSel_Hint((seatSelIdx + 1).ToString() + ". " + seatSelWhy);
			}
			return true;
		}
		if (w && w.GetName() == "SeatSelBackdrop")
		{
			Close();
			return true;
		}
		return false;
	}

	override bool OnMouseEnter(Widget w, int x, int y)
	{
		int seatSelIdx = SeatSel_IdxOf(w);
		if (seatSelIdx < 0)
			return false;
		int seatSelOld = m_SeatSelHover;
		m_SeatSelHover = seatSelIdx;
		if (seatSelOld >= 0 && seatSelOld != seatSelIdx)
			SeatSel_Paint(seatSelOld);
		SeatSel_Paint(seatSelIdx);
		return true;
	}

	override bool OnMouseLeave(Widget w, Widget enterW, int x, int y)
	{
		int seatSelIdx = SeatSel_IdxOf(w);
		if (seatSelIdx < 0 || seatSelIdx != m_SeatSelHover)
			return false;
		m_SeatSelHover = -1;
		SeatSel_Paint(seatSelIdx);
		return true;
	}
};
