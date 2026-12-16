// SeatSelector server settings: $profile:SeatSelector\SeatSelector.json (the server's profile folder).
// The server reads the file once at mission start and writes it back (your values, checked; the "_Info" descriptions
// current), so a missing file gets the defaults; an unreadable one is left alone. Each client gets the
// values when it connects, at the same point and in the same way vanilla sends cfggameplay.json: a target-less RPC sent
// from MissionServer.OnEvent(ClientPrepareEventTypeID) and read in DayZGame.OnRPC. Clients use them for the menu and its
// pre-check; the server checks every get-in with its own copy, so a client can't widen anything.
// The data class and its JsonFileLoader live in 3_Game, so they add nothing to the shared 4_World script memory.

const int SEATSEL_RPC_SETTINGS = 0x53534531;	// "SSE1": SeatSelector settings, server -> client

//! JSON has no comments: each setting has a "<name>_Info" text right above it (the serializer keeps this member order).
//! The texts are set by the mod and rewritten on every server start, so they are always there and current.
class SeatSelSettingsData
{
	string Info;
	string Version_Info;
	int Version;
	string MenuStyle_Info;
	int MenuStyle;			// 0 = scroll: vanilla-style prompt, one seat at a time, mouse wheel. 1 = list: every seat in a list + markers, click one
	string SeatsShown_Info;
	int SeatsShown;			// 0 = closest: only seats whose door you stand at. 1 = all: any free seat from anywhere near the vehicle
	string VehicleReach_Info;
	float VehicleReach;		// m from the vehicle's hull (sideways) that the menu works from
	string DoorReach_Info;
	float DoorReach;		// m from a seat's door point when SeatsShown is 0 (vanilla get-in: 1.0)
	string AutoOpenDoors_Info;
	int AutoOpenDoors;		// 1 = picking a seat behind a closed door opens it first (vanilla's open-door action, so lock mods still apply)

	void SeatSelSettingsData()
	{
		Version = 1;
		MenuStyle = 0;
		SeatsShown = 0;
		VehicleReach = 2.0;
		DoorReach = 1.5;
		AutoOpenDoors = 0;
		SeatSel_SetInfo();
	}

	void SeatSel_SetInfo()
	{
		Info = "SeatSelector settings. Each setting has a description above it. Restart the server after changing anything.";
		Version_Info = "Settings file version. Do not change it.";
		MenuStyle_Info = "0 = scroll: a prompt like vanilla's shows one seat at a time; scroll the mouse wheel, press the seat key to get in. 1 = list: every seat in a list with numbered markers on the vehicle; click a seat.";
		SeatsShown_Info = "0 = only the seats whose door you are standing at (within DoorReach). 1 = any free seat, from anywhere within VehicleReach of the vehicle.";
		VehicleReach_Info = "How close to the side of the vehicle you must be for the menu to work, in metres (0.5 to 10).";
		DoorReach_Info = "When SeatsShown is 0: how close to a seat's door you must be, in metres (0.5 to 10). Vanilla uses 1.0.";
		AutoOpenDoors_Info = "1 = picking a seat behind a closed door opens the door, then gets you in. Locked doors stay shut, and the door must be within 2 m. 0 = off.";
	}

	//! anything but 0 / 1 falls back to 0, distances are kept between 0.5 and 10 m
	void SeatSel_Validate()
	{
		MenuStyle = SeatSel_ZeroOne("MenuStyle", MenuStyle);
		SeatsShown = SeatSel_ZeroOne("SeatsShown", SeatsShown);
		AutoOpenDoors = SeatSel_ZeroOne("AutoOpenDoors", AutoOpenDoors);
		VehicleReach = Math.Clamp(VehicleReach, 0.5, 10.0);
		DoorReach = Math.Clamp(DoorReach, 0.5, 10.0);
	}

	protected int SeatSel_ZeroOne(string seatSelKey, int seatSelValue)
	{
		if (seatSelValue == 0 || seatSelValue == 1)
			return seatSelValue;
		Print("[SeatSelector] " + seatSelKey + " " + seatSelValue + " is not 0 or 1, using 0");
		return 0;
	}
}

class SeatSelSettings
{
	protected static ref SeatSelSettingsData s_SeatSelData;	// the one settings object (defaults until loaded / received)

	static SeatSelSettingsData Get()
	{
		if (!s_SeatSelData)
			s_SeatSelData = new SeatSelSettingsData();
		return s_SeatSelData;
	}

	static bool IsListStyle()
	{
		return Get().MenuStyle == 1;
	}

	static bool ShowsAllSeats()
	{
		return Get().SeatsShown == 1;
	}

	static bool AutoOpensDoors()
	{
		return Get().AutoOpenDoors == 1;
	}

	//! server, once at mission start. The file is written back (values as loaded and checked, descriptions current), so a
	//! missing file gets the defaults and an older one gets new settings / descriptions. A file that can't be read is left
	//! alone for the owner to fix; the defaults run until then.
	static void SeatSel_LoadServer()
	{
		string seatSelDir = "$profile:SeatSelector";
		string seatSelPath = seatSelDir + "/SeatSelector.json";
		SeatSelSettingsData seatSelData = new SeatSelSettingsData();
		string seatSelErr;
		bool seatSelWrite = true;
		if (FileExist(seatSelPath))
		{
			if (!JsonFileLoader<SeatSelSettingsData>.LoadFile(seatSelPath, seatSelData, seatSelErr))
			{
				Print("[SeatSelector] could not read " + seatSelPath + " (left as it is), using the defaults: " + seatSelErr);
				seatSelData = new SeatSelSettingsData();
				seatSelWrite = false;
			}
		}
		else if (!FileExist(seatSelDir))
		{
			MakeDirectory(seatSelDir);
		}
		seatSelData.SeatSel_Validate();
		seatSelData.SeatSel_SetInfo();
		if (seatSelWrite && !JsonFileLoader<SeatSelSettingsData>.SaveFile(seatSelPath, seatSelData, seatSelErr))
			Print("[SeatSelector] could not write " + seatSelPath + ": " + seatSelErr);
		s_SeatSelData = seatSelData;
		Print(string.Format("[SeatSelector] MenuStyle %1, SeatsShown %2, VehicleReach %3, DoorReach %4, AutoOpenDoors %5", seatSelData.MenuStyle, seatSelData.SeatsShown, seatSelData.VehicleReach, seatSelData.DoorReach, seatSelData.AutoOpenDoors));
	}

	//! server -> one client, when it connects
	static void SeatSel_SendTo(PlayerIdentity seatSelTo)
	{
		if (!seatSelTo)
			return;
		SeatSelSettingsData seatSelData = Get();
		ScriptRPC seatSelRpc = new ScriptRPC();
		seatSelRpc.Write(seatSelData.Version);
		seatSelRpc.Write(seatSelData.MenuStyle);
		seatSelRpc.Write(seatSelData.SeatsShown);
		seatSelRpc.Write(seatSelData.VehicleReach);
		seatSelRpc.Write(seatSelData.DoorReach);
		seatSelRpc.Write(seatSelData.AutoOpenDoors);
		seatSelRpc.Send(null, SEATSEL_RPC_SETTINGS, true, seatSelTo);
	}

	//! client: the server's values replace the defaults; a short or broken message keeps what we had
	static void SeatSel_Receive(ParamsReadContext seatSelCtx)
	{
		SeatSelSettingsData seatSelData = new SeatSelSettingsData();
		if (!seatSelCtx.Read(seatSelData.Version) || !seatSelCtx.Read(seatSelData.MenuStyle) || !seatSelCtx.Read(seatSelData.SeatsShown))
			return;
		if (!seatSelCtx.Read(seatSelData.VehicleReach) || !seatSelCtx.Read(seatSelData.DoorReach) || !seatSelCtx.Read(seatSelData.AutoOpenDoors))
			return;
		seatSelData.SeatSel_Validate();
		s_SeatSelData = seatSelData;
	}
}

modded class DayZGame
{
	override void OnRPC(PlayerIdentity sender, Object target, int rpc_type, ParamsReadContext ctx)
	{
		if (rpc_type == SEATSEL_RPC_SETTINGS && !target)
		{
			if (!IsDedicatedServer())		// only the server's word counts; anything a client sends with this id is ignored
				SeatSelSettings.SeatSel_Receive(ctx);
			return;
		}
		super.OnRPC(sender, target, rpc_type, ctx);
	}
};
