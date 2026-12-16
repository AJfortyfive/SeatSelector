// SeatSelector: pick a vehicle seat from a menu instead of hunting for its "Get in" spot.
// The actions below ARE the vanilla get-in / switch-seat / open-door actions; only how the seat is targeted differs.
// Every mod's hooks on the vanilla classes still run (claims, locks, raised cabins, custom door points), and the server
// checks each one like any other action (ActionBase.Can). None of them is in any vehicle's action list: only the seat
// menu (5_Mission) starts them, through ActionManagerClient.PerformActionStart.
// Settings (server json, synced to clients): SeatSelSettings in 3_Game.
// No synced variables, nothing per frame: plain ActionBase / ActionInteractBase actions don't re-run their condition while
// they play (only AnimatedActionBase does), so each check runs once per menu open / step / pick / server start.

//! get in. SeatsShown 0 (closest): from within DoorReach of the seat's own door (vanilla: 1 m and the crosshair on it).
//! SeatsShown 1 (all): from anywhere within VehicleReach of the hull. Either way nothing solid may be between you and the seat's door
//! (vanilla gets that from the crosshair ray, which a wall stops).
class ActionSeatSelGetIn : ActionGetInTransport
{
	static const float SEATSEL_HEIGHT = 1.5;	// m above / below the collision box the menu still works from
	static bool s_SeatSelChecking;				// true only while our own checks call CanReachSeatFromDoors (CarScript below)

	override void CreateConditionComponents()
	{
		m_ConditionItem = new CCINone;
		m_ConditionTarget = new CCTNone;		// reach = SeatSel_InReach + the door check, not the cursor's
	}

	override bool ActionCondition(PlayerBase player, ActionTarget target, ItemBase item)
	{
		if (!target)
			return false;
		Transport seatSelVeh = Transport.Cast(target.GetObject());
		if (!seatSelVeh || !ActionSeatSelGetIn.SeatSel_InReach(player, seatSelVeh))
			return false;
		s_SeatSelChecking = true;
		bool seatSelOK = super.ActionCondition(player, target, item);
		s_SeatSelChecking = false;
		if (!seatSelOK)
			return false;
		return ActionSeatSelGetIn.SeatSel_PathClear(player, seatSelVeh, seatSelVeh.CrewPositionIndex(target.GetComponentIndex()));
	}

	//! is the player near the vehicle's hull? Model-space collision box, so long helis and trucks work.
	static bool SeatSel_InReach(PlayerBase seatSelPl, Transport seatSelVeh)
	{
		if (!seatSelPl || !seatSelVeh)
			return false;
		float seatSelReach = SeatSelSettings.Get().VehicleReach;
		vector seatSelBox[2];
		if (!seatSelVeh.GetCollisionBox(seatSelBox))
		{
			float seatSelR = seatSelVeh.GetCollisionRadius() + seatSelReach;
			return vector.DistanceSq(seatSelPl.GetPosition(), seatSelVeh.GetPosition()) <= seatSelR * seatSelR;
		}
		vector seatSelLocal = seatSelVeh.WorldToModel(seatSelPl.GetPosition());
		float seatSelDX = Math.Max(Math.Max(seatSelBox[0][0] - seatSelLocal[0], seatSelLocal[0] - seatSelBox[1][0]), 0);
		float seatSelDY = Math.Max(Math.Max(seatSelBox[0][1] - seatSelLocal[1], seatSelLocal[1] - seatSelBox[1][1]), 0);
		float seatSelDZ = Math.Max(Math.Max(seatSelBox[0][2] - seatSelLocal[2], seatSelLocal[2] - seatSelBox[1][2]), 0);
		return seatSelDY <= SEATSEL_HEIGHT && seatSelDX * seatSelDX + seatSelDZ * seatSelDZ <= seatSelReach * seatSelReach;
	}

	//! can the player get in this seat from where they stand, as far as distance goes? The same test as vanilla's get-in
	//! (any selection of the action component, CanReachSeatFromDoors), widened by the settings. Used by the menu.
	static bool SeatSel_AtDoor(PlayerBase seatSelPl, Transport seatSelVeh, int seatSelComp)
	{
		if (!seatSelPl || !seatSelVeh || seatSelComp < 0)
			return false;
		TStringArray seatSelSels = new TStringArray;
		seatSelVeh.GetActionComponentNameList(seatSelComp, seatSelSels);
		vector seatSelFrom = seatSelPl.GetPosition();
		bool seatSelNear = false;
		s_SeatSelChecking = true;
		foreach (string seatSelSel : seatSelSels)
		{
			if (seatSelVeh.CanReachSeatFromDoors(seatSelSel, seatSelFrom, 1.0))
			{
				seatSelNear = true;
				break;
			}
		}
		s_SeatSelChecking = false;
		return seatSelNear;
	}

	//! nothing solid between the player and the spot where this seat's get-in starts (CrewEntryWS)? One ray at chest
	//! height against walking collision (Geometry LOD): base walls, fences, gates, building walls, trees and other
	//! vehicles block it; this vehicle and everything on it (doors, wheels), people, infected and animals don't.
	//! Proxy hits are judged by the object they belong to (RaycastRVResult.parent), which only RaycastRVProxy reports;
	//! its results array is the engine's own type (3_Game) and lives only for this call.
	static bool SeatSel_PathClear(PlayerBase seatSelPl, Transport seatSelVeh, int seatSelCrewIdx)
	{
		if (!seatSelPl || !seatSelVeh || seatSelCrewIdx < 0)
			return false;
		vector seatSelEntry;
		vector seatSelEntryDir;
		seatSelVeh.CrewEntryWS(seatSelCrewIdx, seatSelEntry, seatSelEntryDir);
		vector seatSelFrom = seatSelPl.GetPosition();
		seatSelFrom[1] = seatSelFrom[1] + 1.0;
		seatSelEntry[1] = seatSelEntry[1] + 1.0;

		RaycastRVParams seatSelRay = new RaycastRVParams(seatSelFrom, seatSelEntry, seatSelPl, 0.0);
		seatSelRay.type = ObjIntersectGeom;
		seatSelRay.flags = CollisionFlags.ALLOBJECTS;
		array<ref RaycastRVResult> seatSelHits = new array<ref RaycastRVResult>;
		if (!DayZPhysics.RaycastRVProxy(seatSelRay, seatSelHits))
			return true;
		foreach (RaycastRVResult seatSelHit : seatSelHits)
		{
			if (!seatSelHit)
				continue;
			Object seatSelObj = seatSelHit.obj;
			if (seatSelHit.hierLevel > 0 && seatSelHit.parent)
				seatSelObj = seatSelHit.parent;
			if (!seatSelObj || seatSelObj == seatSelVeh || seatSelObj == seatSelPl)
				continue;
			if (seatSelObj.IsMan() || seatSelObj.IsInherited(DayZCreature))
				continue;
			EntityAI seatSelEnt = EntityAI.Cast(seatSelObj);
			if (seatSelEnt)
			{
				EntityAI seatSelRoot = seatSelEnt.GetHierarchyRoot();
				if (seatSelRoot == seatSelVeh || (seatSelRoot && seatSelRoot.IsMan()))
					continue;
			}
			return false;
		}
		return true;
	}
};

//! AutoOpenDoors: vanilla's "open door" from outside, started by the menu on the door of the seat picked when that door is
//! closed. It IS ActionOpenCarDoorsOutside (its condition, reach, lock hooks, animation and server side all run); the only
//! addition: when it ends on the client, the get-in for the picked seat starts (next frame, once, re-checked first).
class ActionSeatSelOpenDoor : ActionOpenCarDoorsOutside
{
	static Transport s_SeatSelNextVeh;			// the get-in waiting for this door (client only; cleared when used)
	static int s_SeatSelNextComp = -1;

	//! the vanilla open-door target for a seat's door: the door attachment + its action component for the seat's door
	//! selection. null when the seat has no door that this action can work on.
	static ActionTarget SeatSel_DoorTarget(Transport seatSelVeh, int seatSelCrewIdx)
	{
		CarScript seatSelCar = CarScript.Cast(seatSelVeh);
		if (!seatSelCar || seatSelCrewIdx < 0)
			return null;
		CarDoor seatSelDoor = CarDoor.Cast(seatSelCar.FindAttachmentBySlotName(seatSelCar.GetDoorInvSlotNameFromSeatPos(seatSelCrewIdx)));
		string seatSelDoorSel = seatSelCar.GetDoorSelectionNameFromSeatPos(seatSelCrewIdx);
		if (!seatSelDoor || seatSelDoorSel == "")
			return null;
		TIntArray seatSelComps = new TIntArray;
		seatSelDoor.GetActionComponentsForSelectionName(seatSelDoor.GetViewGeometryLevel(), seatSelDoorSel, seatSelComps);
		if (seatSelComps.Count() == 0)
			seatSelDoor.GetActionComponentsForSelectionName(seatSelDoor.GetFireGeometryLevel(), seatSelDoorSel, seatSelComps);
		if (seatSelComps.Count() == 0)
			return null;
		return new ActionTarget(seatSelDoor, seatSelCar, seatSelComps[0], seatSelDoor.GetPosition(), 0);
	}

	override void OnEndClient(ActionData action_data)
	{
		super.OnEndClient(action_data);
		if (!s_SeatSelNextVeh)
			return;
		Transport seatSelVeh = s_SeatSelNextVeh;
		int seatSelComp = s_SeatSelNextComp;
		s_SeatSelNextVeh = null;
		s_SeatSelNextComp = -1;
		GetGame().GetCallQueue(CALL_CATEGORY_GUI).Call(SeatSel_GetInNow, seatSelVeh, seatSelComp);
	}

	//! the door action is over: get in if the seat still allows it (a lock or someone faster leaves it shut / taken)
	void SeatSel_GetInNow(Transport seatSelVeh, int seatSelComp)
	{
		PlayerBase seatSelPl = PlayerBase.Cast(GetGame().GetPlayer());
		if (!seatSelPl || !seatSelVeh)
			return;
		ActionManagerClient seatSelAm = ActionManagerClient.Cast(seatSelPl.GetActionManager());
		ActionBase seatSelAct = ActionManagerBase.GetAction(ActionSeatSelGetIn);
		if (!seatSelAm || !seatSelAct || seatSelAm.GetRunningAction())
			return;
		vector seatSelPos;
		vector seatSelDir;
		seatSelVeh.CrewEntryWS(seatSelVeh.CrewPositionIndex(seatSelComp), seatSelPos, seatSelDir);
		ActionTarget seatSelTgt = new ActionTarget(seatSelVeh, null, seatSelComp, seatSelPos, 0);
		ItemBase seatSelItem = seatSelPl.GetItemInHands();
		if (seatSelAct.Can(seatSelPl, seatSelTgt, seatSelItem))
			seatSelAm.PerformActionStart(seatSelAct, seatSelTgt, seatSelItem);
	}
};

//! switch seats from the menu: the vanilla checks (seat free, CanReachSeatFromSeat) without vanilla's "2 m from the
//! vehicle origin" target check (CCTObject), which the back seats of a long heli are past. In its place: the target
//! must be the vehicle the player sits in, and no get-in / get-out / seat switch may be running.
class ActionSeatSelSwitch : ActionSwitchSeats
{
	override void CreateConditionComponents()
	{
		m_ConditionItem = new CCINone;
		m_ConditionTarget = new CCTNone;
	}

	override bool ActionCondition(PlayerBase player, ActionTarget target, ItemBase item)
	{
		if (!target)
			return false;
		HumanCommandVehicle seatSelHcv = player.GetCommand_Vehicle();
		if (!seatSelHcv || seatSelHcv.GetTransport() != target.GetObject() || seatSelHcv.IsGettingIn() || seatSelHcv.IsGettingOut() || seatSelHcv.IsSwitchSeat())
			return false;
		return super.ActionCondition(player, target, item);
	}
};

modded class ActionConstructor
{
	override void RegisterActions(TTypenameArray actions)
	{
		super.RegisterActions(actions);
		actions.Insert(ActionSeatSelGetIn);
		actions.Insert(ActionSeatSelSwitch);
		actions.Insert(ActionSeatSelOpenDoor);
	}
};

//! while our checks run (and only then), vanilla's "1 m from the seat's door point" becomes DoorReach (SeatsShown 0) or
//! any distance (SeatsShown 1: SeatSel_InReach is the reach rule). Always through super, so every other layer of this check
//! still runs (custom door points on modded vehicles). Vehicles that override it without super (some aircraft, boats)
//! return true already and rely on SeatSel_InReach.
modded class CarScript
{
	override bool CanReachSeatFromDoors(string pSeatSelection, vector pFromPos, float pDistance = 1.0)
	{
		float seatSelDist = pDistance;
		if (ActionSeatSelGetIn.s_SeatSelChecking)
		{
			if (SeatSelSettings.ShowsAllSeats())
				seatSelDist = 1000.0;
			else if (seatSelDist < SeatSelSettings.Get().DoorReach)
				seatSelDist = SeatSelSettings.Get().DoorReach;
		}
		return super.CanReachSeatFromDoors(pSeatSelection, pFromPos, seatSelDist);
	}
};
