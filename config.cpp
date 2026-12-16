// SeatSelector (AJ45) - pick a vehicle seat from a menu. Look at a vehicle you stand next to (or sit in one) and press the
// seat key (default Y, vanilla "Vehicle" keybind tab). The server picks the style and the rules in
// $profile:SeatSelector\SeatSelector.json (written with the defaults on first start, see the README):
//   MenuStyle 0 (vanilla-style prompt, one seat at a time, mouse wheel) or 1 (every seat + markers, click),
//   SeatsShown 0 (only seats whose door you stand at) or 1 (any free seat from near the vehicle),
//   VehicleReach / DoorReach in metres, AutoOpenDoors 0 / 1 (picking a seat behind a closed door opens it first).
// The get-in / seat switch / door opening are the vanilla actions, targeted differently, so the server checks them like
// any vanilla one and every mod's hooks on them still apply. One RPC: the settings, server -> client, on connect.
// No synced variables, no persistence, nothing per frame (the keys are LocalPress checks; the rest is events).
class CfgPatches
{
	class SeatSelector
	{
		units[] = {};
		weapons[] = {};
		requiredVersion = 0.1;
		requiredAddons[] = {"DZ_Data", "DZ_Scripts"};		// RFFS helis optional: found by name (SeatSel_IsAircraft)
	};
};
class CfgMods
{
	class SeatSelector
	{
		dir = "SeatSelector";
		picture = "";
		action = "";
		hideName = "1";
		hidePicture = "1";
		name = "SeatSelector";
		credits = "AJ45";
		author = "AJ45";
		authorID = "0";
		version = "1.0";
		extra = "0";
		type = "mod";
		inputs = "SeatSelector/data/inputs.xml";		// UASeatSelMenu
		dependencies[] = {"Game", "World", "Mission"};
		class defs
		{
			class gameScriptModule
			{
				value = "";
				files[] = {"SeatSelector/scripts/3_Game"};
			};
			class worldScriptModule
			{
				value = "";
				files[] = {"SeatSelector/scripts/4_World"};
			};
			class missionScriptModule
			{
				value = "";
				files[] = {"SeatSelector/scripts/5_Mission"};
			};
		};
	};
};
