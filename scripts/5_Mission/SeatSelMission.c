// SeatSelector: the seat key (UASeatSelMenu) on the client, the settings on the server.
// Client: keybind checks only (LocalPress), the way vanilla's own MissionGameplay.OnUpdate drives its action scroll and
// closes its menus on UAUIBack. Closed: a press opens the menu in the server's style. Open (ours on top): Esc closes; the
// seat key takes the shown seat (scroll) or closes (list); the mouse wheel steps (scroll; vanilla's UANextAction /
// UAPrevAction, which the "menu" input exclude leaves on). Runs after super, so vanilla has already seen this frame's Esc
// with our menu up and won't also open the pause menu, and with a menu up vanilla's own action scroll is skipped.
// Server: settings read once at mission start, sent to each client at vanilla's cfggameplay sync point.
modded class MissionGameplay
{
	protected UAInput m_SeatSelKeyIn;
	protected bool m_SeatSelKeyLooked;
	protected ref SeatSelMenuBase m_SeatSelMenu;	// the open (or last) seat menu; the UI manager does not keep script menus alive

	override void OnUpdate(float timeslice)
	{
		super.OnUpdate(timeslice);
		if (!m_SeatSelKeyLooked)
		{
			m_SeatSelKeyLooked = true;
			m_SeatSelKeyIn = GetUApi().GetInputByName("UASeatSelMenu");
		}
		bool seatSelPress = m_SeatSelKeyIn && m_SeatSelKeyIn.LocalPress();
		if (m_SeatSelMenu && GetGame().GetUIManager().GetMenu() == m_SeatSelMenu)
		{
			if (GetUApi().GetInputByID(UAUIBack).LocalPress())
				m_SeatSelMenu.Close();
			else if (seatSelPress)
				m_SeatSelMenu.SeatSel_KeyPress();
			else if (GetUApi().GetInputByID(UANextAction).LocalPress())
				m_SeatSelMenu.SeatSel_Step(1);
			else if (GetUApi().GetInputByID(UAPrevAction).LocalPress())
				m_SeatSelMenu.SeatSel_Step(-1);
			return;
		}
		if (seatSelPress)
			SeatSel_Open();
	}

	//! open the seat menu for the vehicle the player sits in / looks at / stands next to; nothing when no menu may open
	protected void SeatSel_Open()
	{
		if (GetGame().GetUIManager().GetMenu())
			return;
		PlayerBase seatSelPl = PlayerBase.Cast(GetGame().GetPlayer());
		if (!seatSelPl || !seatSelPl.IsAlive() || seatSelPl.IsUnconscious())
			return;
		HumanCommandVehicle seatSelHcv = seatSelPl.GetCommand_Vehicle();
		if (seatSelHcv && (seatSelHcv.IsGettingIn() || seatSelHcv.IsGettingOut() || seatSelHcv.IsSwitchSeat()))
			return;
		Transport seatSelVeh = SeatSelMenuBase.SeatSel_PickVehicle(seatSelPl);
		if (!seatSelVeh || seatSelVeh.CrewSize() <= 0)
		{
			NotificationSystem.AddNotificationExtended(2.5, "Seats", "No vehicle in reach: stand next to one and look at it.");
			return;
		}
		if (SeatSelSettings.IsListStyle())
			m_SeatSelMenu = new SeatSelListMenu();
		else
			m_SeatSelMenu = new SeatSelScrollMenu();
		m_SeatSelMenu.SeatSel_Set(seatSelVeh, seatSelHcv != null);
		GetGame().GetUIManager().ShowScriptedMenu(m_SeatSelMenu, null);
	}
};

modded class MissionServer
{
	override void OnInit()
	{
		super.OnInit();
		SeatSelSettings.SeatSel_LoadServer();
	}

	//! each client gets the settings where vanilla sends it cfggameplay.json (ClientPrepareEventTypeID)
	override void OnEvent(EventType eventTypeId, Param params)
	{
		if (eventTypeId == ClientPrepareEventTypeID)
		{
			ClientPrepareEventParams seatSelPrep;
			if (Class.CastTo(seatSelPrep, params))
				SeatSelSettings.SeatSel_SendTo(seatSelPrep.param1);
		}
		super.OnEvent(eventTypeId, params);
	}
};
