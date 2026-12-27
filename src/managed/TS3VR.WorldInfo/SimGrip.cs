using System;
using Sims3.Gameplay;
using Sims3.Gameplay.Actors;
using Sims3.Gameplay.Abstracts;
using Sims3.Gameplay.ActorSystems;
using Sims3.Gameplay.Interactions;
using Sims3.Gameplay.ObjectComponents;
using Sims3.Gameplay.Autonomy;
using Sims3.Gameplay.CAS;
using Sims3.Gameplay.Core;
using Sims3.SimIFace;
using Sims3.SimIFace.RouteDestinations;

namespace TS3VR.WorldInfo
{
    public sealed partial class Bridge
    {
        public static volatile int SimGripEpoch;
        public static int SimGripCount;
        public static readonly ulong[] SimGripIds = new ulong[16];
        public static readonly float[] SimGripCenters = new float[16 * 3];
        public static volatile int SimGripProbeEpoch;
        public static int SimGripProbeMask;
        public static readonly float[] SimGripProbePositions = new float[6];
        // Shares SimGripEpoch. Non-Sim targets are separate from the Sim candidate list.
        public static int PinchMode;
        public static readonly ulong[] PinchIds = new ulong[2];
        public static readonly float[] PinchCenters = new float[6];

        // Same user tool as the stock window. A catalogue purchase, eyedropper,
        // sledgehammer or active preview must never be redirected by a pinch.
        private static bool EmptyHandTool(bool buying)
        {
            Type controller = buying ? typeof(Sims3.UI.BuyController) : typeof(Sims3.UI.BuildController);
            var field = Field(controller, "sController");
            object owner = field == null ? null : field.GetValue(null);
            if (owner == null || PlacementError != 0 || PlacementHeld.IsValid) return false;
            Sims3.UI.Button button = Value(owner, buying ? "mHandButton" : "mCatalogHandToolButton") as Sims3.UI.Button;
            return button != null && button.Selected;
        }

        // GameObject.BoundingBox is relative to the object transform. The
        // origin alone misses a chair back, a tabletop or an elevated light.
        private static Vector3 ContactPoint(GameObject obj, Vector3 pad, out Vector3 interior)
        {
            Vector3 p = obj.Position;
            interior = p;
            BoundingBox box = obj.BoundingBox;
            Vector3 f = obj.ForwardVector;
            float len = (float)Math.Sqrt(f.x*f.x + f.z*f.z);
            if (!(len > .001f) || !FiniteGrip(len) ||
                !(box.max.x >= box.min.x && box.max.y >= box.min.y && box.max.z >= box.min.z))
                return p;
            float x = f.x/len, z = f.z/len, dx = pad.x-p.x, dz = pad.z-p.z;
            float across = Math.Max(box.min.x, Math.Min(box.max.x, dx*z - dz*x));
            float along = Math.Max(box.min.z, Math.Min(box.max.z, dx*x + dz*z));
            float height = Math.Max(box.min.y, Math.Min(box.max.y, pad.y-p.y));
            // The broad contact box can extend beyond the rendered mesh.
            // Test the footprint's interior for a real Stock hit, never the
            // silhouette's exact edge. Keep height and the original reach.
            float halfX=(box.max.x-box.min.x)*.5f, halfZ=(box.max.z-box.min.z)*.5f;
            float marginX=Math.Min(.085f,halfX), marginZ=Math.Min(.085f,halfZ);
            float a = Math.Max(box.min.x+marginX, Math.Min(box.max.x-marginX, across));
            float b = Math.Max(box.min.z+marginZ, Math.Min(box.max.z-marginZ, along));
            if (halfX <= .24f && halfZ <= .24f) { a=box.min.x+halfX; b=box.min.z+halfZ; }
            interior = new Vector3(p.x+a*z+b*x,p.y+height,p.z-a*x+b*z);
            return new Vector3(p.x+across*z+along*x,p.y+height,p.z-across*x+along*z);
        }

        private static void ProbeMovable(int h, Vector3 pad)
        {
            // Bounded palm query on the simulation thread. A geometry match
            // merely proposes the target. Stock must then hit the same GUID.
            try
            {
                const float reach = .26f;
                Array nearby = Sims3.SimIFace.Queries.GetObjects(typeof(GameObject), pad, 4f);
                if (nearby == null) return;
                float best = reach;
                foreach (GameObject obj in nearby)
                {
                    if (obj == null || obj is Sim || !obj.InWorld) continue;
                    try
                    {
                        Vector3 pos = obj.Position;
                        float origin = GripDistance(pad,pos);
                        Vector3 interior;
                        Vector3 point = ContactPoint(obj,pad,out interior);
                        float gap = GripDistance(pad,point);
                        // Preserve the centred pick on small or flat items.
                        if (origin < reach && (gap >= origin || GripDistance(point,pos)<.15f))
                        { point=pos; gap=origin; }
                        else if (gap < best)
                        {
                            float inset = GripDistance(interior,pad);
                            if (inset < reach) point=interior;
                            else if (FiniteGrip(inset) && gap < reach-.005f)
                            {
                                // A thin object can be touched at the corner while its centre
                                // is just beyond reach. Stay on the segment inside the box.
                                // Convexity bounds the pick distance by the interpolated gaps.
                                float t=(reach-.005f-gap)/(inset-gap);
                                point = point+(interior-point)*t;
                            }
                        }
                        if (!(gap < best) || !AtWorldPoint(point) || !CanStartLiveDrag(obj.ObjectId.Value)) continue;
                        best = gap;
                        PinchCenters[h*3] = point.x;
                        PinchCenters[h*3+1] = point.y;
                        PinchCenters[h*3+2] = point.z;
                        PinchIds[h] = obj.ObjectId.Value;
                    }
                    catch (ResetException) { throw; }
                    catch (Exception) { } // An unloading object cannot hide another candidate.
                }
            }
            catch (ResetException) { throw; }
            catch (Exception) { PinchIds[h] = 0; }
        }

        public static volatile int SimGripSequence, SimGripAcknowledged;
        public static volatile int SimGripFlightEpoch, SimGripFlightEpochB;
        public static int SimGripOperation, SimGripWorld, SimGripResult;
        public static ulong SimGripActor;
        public static float SimGripX, SimGripY, SimGripZ;
        public static readonly float[] SimGripFrame = new float[6];

        public static volatile int SimGripSequenceB, SimGripAcknowledgedB;
        public static int SimGripOperationB, SimGripWorldB, SimGripResultB;
        public static ulong SimGripActorB;
        public static float SimGripXB, SimGripYB, SimGripZB;
        public static readonly float[] SimGripFrameB = new float[6];

        // Return the committed actor pose with the acknowledgement. The
        // rendering thread never calls game methods or writes game state.
        public static readonly float[] SimGripPose = new float[26];
        public static readonly float[] SimGripPoseB = new float[26];

        private enum GripOperation { Begin = 1, Move, Place, Toss, Cancel, Transfer, RetryBegin }
        private enum GripResult { Held = 1, Rejected, Placed, Tossing, SentHome, Restored, Waiting }
        private const long GripLease = TimeSpan.TicksPerMillisecond * 750;
        private static long nextGripSnapshot, gripSuspendedUntil;
        private static readonly GripState primaryGrip = new GripState(false);
        private static readonly GripState secondaryGrip = new GripState(true);

        private static bool GripOwns(ulong id)
        {
            return id != 0 && ((primaryGrip.heldSim != null && primaryGrip.heldSim.ObjectId.Value == id) ||
                               (secondaryGrip.heldSim != null && secondaryGrip.heldSim.ObjectId.Value == id));
        }

        private static bool AlreadyHeld(Sim actor)
        {
            return primaryGrip.heldSim == actor || secondaryGrip.heldSim == actor;
        }

        private static int sampledGripProbes;
        private static long gripProbeUpdated;
        private static bool ClearPlannedActions(Sim actor)
        {
            InteractionQueue queue = actor.InteractionQueue;
            if (queue == null || queue.RunningInteraction != null) return false;
            if (queue.Count == 0) return true;
            // Do not partially clear a protected queue. Only the initial
            // physical pickup may cancel replaceable, not yet started tasks.
            foreach (InteractionInstance task in queue.InteractionList)
                if (task == null || !task.CancellableByPlayer || task.IsSocialInteraction) return false;
            queue.CancelAllInteractions();
            return queue.Count == 0 && actor.CurrentInteraction == null;
        }

        private static bool FiniteGrip(float value)
        {
            return !Single.IsNaN(value) && !Single.IsInfinity(value);
        }

        private static bool AtWorldPoint(Vector3 position)
        {
            if (!FiniteGrip(position.x) || !FiniteGrip(position.y) || !FiniteGrip(position.z)) return false;
            Rect bounds = World.GetTerrainExtents();
            return position.x >= Math.Min(bounds.TopLeft.x, bounds.BottomRight.x) &&
                   position.x <= Math.Max(bounds.TopLeft.x, bounds.BottomRight.x) &&
                   position.z >= Math.Min(bounds.TopLeft.y, bounds.BottomRight.y) &&
                   position.z <= Math.Max(bounds.TopLeft.y, bounds.BottomRight.y);
        }

        private static float GripDistance(Vector3 a, Vector3 b)
        {
            Vector3 delta = a - b;
            return (float)Math.Sqrt(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z);
        }

        private static Vector3 GripCenter(Sim actor)
        {
            Vector3 position = actor.Position;
            SimDescription sim = actor.SimDescription;
            float height = sim.Baby ? .14f : sim.Toddler ? .28f : sim.Child ? .78f : 1.05f;
            return new Vector3(position.x, position.y + height, position.z);
        }

        private static float EaseGrip(float t)
        {
            t = Math.Min(1f, Math.Max(0f, t));
            return t * t * (3f - 2f * t);
        }

        private static bool SafeBody(Sim actor)
        {
            return actor != null && actor.Household != null && actor.InWorld &&
                   actor.LotHome != null && actor.SimDescription != null &&
                   actor.SimDescription.IsHuman && actor.Parent == null &&
                   !actor.IsSleeping && actor.Autonomy != null && !actor.IsGhostOrHasGhostBuff;
        }

        private static bool CanGrip(Sim actor)
        {
            // IsStandingIdle additionally requires a running idle animation.
            // A free standing Sim between two idle clips is still a valid target.
            return SafeBody(actor) && actor.Conversation == null && !actor.IsRouting &&
                   (actor.IsStandingIdle || actor.Posture is Sim.StandingPosture) &&
                   actor.CurrentInteraction == null;
        }

        private static void AddGripActor(Sim actor)
        {
            // Include busy people in the contact test. Eligibility is rechecked
            // at pickup, so a denied pinch can give feedback on that hand.
            if (SimGripCount == SimGripIds.Length || actor == null || AlreadyHeld(actor) ||
                !actor.InWorld || actor.SimDescription == null || !actor.SimDescription.IsHuman) return;
            Vector3 center = GripCenter(actor);
            if (!AtWorldPoint(center)) return;
            ulong id = actor.ObjectId.Value;
            for (int i = 0; i < SimGripCount; ++i)
                if (SimGripIds[i] == id) return;

            int slot = SimGripCount++;
            SimGripIds[slot] = id;
            SimGripCenters[slot * 3] = center.x;
            SimGripCenters[slot * 3 + 1] = center.y;
            SimGripCenters[slot * 3 + 2] = center.z;
        }

        private static void AddNearbyGripActors(Vector3 palm)
        {
            Array actors = Sims3.SimIFace.Queries.GetObjects(typeof(Sim), palm, 2.8f);
            if (actors != null)
                foreach (Sim actor in actors) AddGripActor(actor);
        }

        private static void PublishGripActors(Household household, long now)
        {
            ++SimGripEpoch;
            try
            {
                SimGripCount = 0;
                int mode = household != null ? 1 : 0;
                if (mode == 0 && now > 0 && now >= gripSuspendedUntil)
                {
                    bool buy = GameStates.IsBuyState;
                    if (buy || GameStates.IsBuildState)
                    {
                        try { if (EmptyHandTool(buy)) mode = buy ? 2 : 3; }
                        catch (ResetException) { throw; }
                        catch (Exception) { }
                    }
                }
                if (mode == 0 || mode != PinchMode) PinchIds[0] = PinchIds[1] = 0;
                PinchMode = mode;
                if (mode == 0) return;

                int epoch = SimGripProbeEpoch;
                int mask = SimGripProbeMask;
                // Bits 0-1 are hands. Bits 2-4 opt out of proximity queries
                // for Sims, live objects and build/buy objects respectively.
                bool skipSims = (mask & 4) != 0;
                bool skipObjects = (mask & (mode == 1 ? 8 : 16)) != 0;
                Vector3 left = new Vector3(SimGripProbePositions[0], SimGripProbePositions[1], SimGripProbePositions[2]);
                Vector3 right = new Vector3(SimGripProbePositions[3], SimGripProbePositions[4], SimGripProbePositions[5]);
                if ((epoch & 1) == 0 && epoch == SimGripProbeEpoch)
                {
                    if (sampledGripProbes != epoch)
                    {
                        sampledGripProbes = epoch;
                        gripProbeUpdated = now;
                        PinchIds[0] = PinchIds[1] = 0;
                        if (!skipObjects && (mask & 1) != 0 && AtWorldPoint(left)) ProbeMovable(0,left);
                        if (!skipObjects && (mask & 2) != 0 && AtWorldPoint(right)) ProbeMovable(1,right);
                    }

                    // Stock spatial query around the palms, including Sims outside the active household.
                    if (!skipSims && household != null && now - gripProbeUpdated <= TimeSpan.TicksPerMillisecond * 320)
                    {
                        if ((mask & 1) != 0 && AtWorldPoint(left))
                            AddNearbyGripActors(left);
                        if ((mask & 2) != 0 && AtWorldPoint(right) && ((mask & 1) == 0 || GripDistance(left, right) > .3f))
                            AddNearbyGripActors(right);
                    }
                }

                if (household == null || skipSims) return;
                foreach (SimDescription member in household.SimDescriptions)
                    AddGripActor(member.CreatedSim);
            }
            finally { ++SimGripEpoch; }
        }

        internal static void StopSimGripBeforeSave()
        {
            gripSuspendedUntil = DateTime.UtcNow.Ticks + TimeSpan.TicksPerSecond;
            try { StopSimGrip(); }
            catch (Exception e) { LastFailure = e.ToString(); }
        }

        private static void StopSimGrip()
        {
            try { primaryGrip.Restore(); }
            finally
            {
                try { secondaryGrip.Restore(); }
                finally { PublishGripActors(null, 0); }
            }
        }

        private static void SimGripTick()
        {
            long now = DateTime.UtcNow.Ticks;
            try
            {
                Sim current = Sim.ActiveActor;
                Household household = now >= gripSuspendedUntil && GameStates.IsLiveState &&
                    current != null ? current.Household : null;
                primaryGrip.Tick(household, now);
                secondaryGrip.Tick(household, DateTime.UtcNow.Ticks);
                if (now >= nextGripSnapshot)
                {
                    nextGripSnapshot = now + TimeSpan.TicksPerMillisecond * 70;
                    PublishGripActors(household, now);
                }
            }
            catch (ResetException) { StopSimGrip(); throw; }
            catch (Exception e)
            {
                try { StopSimGrip(); }
                catch { }
                LastFailure = e.ToString();
            }
        }

        // Slots belong to grabs, not controllers. A transfer keeps the same
        // lease, recovery transform, motion history and counted game locks.
        private sealed class GripState
        {
            private readonly bool second;
            internal GripState(bool secondSlot) { second = secondSlot; }
            private float[] Frame { get { return second ? SimGripFrameB : SimGripFrame; } }
            private int Result
            {
                get { return second ? SimGripResultB : SimGripResult; }
                set { if (second) SimGripResultB = value; else SimGripResult = value; }
            }

            private long flightDuration;
            private float flightLift;
            // A toss is local. Carrying deliberately and setting down has no such limit.
            private const float MaxThrowRange = 32f;
            private long gripLastInput, tossStarted;
            private Household gripPlayerHousehold;
            internal Sim heldSim;
            private Autonomy heldAutonomy;
            private Vector3 gripStartPosition, gripInitialContact, tossOrigin, tossEnd;
            private Matrix44 gripOriginal, gripStanding;
            private Quaternion gripStartRotation, gripReleaseRotation, gripLandingRotation;
            private long gripStarted;
            private float gripHeight;
            private float gripRenderLift;
            // Keep the game root below the hidden floor while the Sim is
            // suspended. Only the exact matching skin and its head effects
            // receive the remaining height. Landing always uses the real path.
            private Vector3 VisibleGripRoot(Vector3 feet, float ground)
            {
                gripRenderLift = FiniteGrip(ground) ? Math.Max(0f, feet.y - ground - 2.4f) : 0f;
                feet.y -= gripRenderLift;
                return feet;
            }

            private Vector3 GripFeet()
            {
                Vector3 p = heldSim.Position;
                p.y += gripRenderLift;
                return p;
            }
            private bool gripSocials, gripInteractions, gripReaction;
            private float gripBlendMs;
            private Vector3 gripLastUp;
            private float gripRotationTravel;
            private long gripRotationTick;
            private Quaternion gripFilteredRotation;
            private Vector3 gripAnchor, gripStroke;
            private int gripReversals;
            private long gripStrokeTick;

            // Only release the counted locks acquired by this grip. Normal
            // social requests originate on other Sims, outside our autonomy gate.
            private void ProtectGrip(Sim actor)
            {
                actor.DisableSocialsOnSim();
                gripSocials = true;
                actor.DisableInteractions(InteractionsDisabledType.All);
                gripInteractions = true;
            }

            private void ReleaseGrip(Sim actor, Autonomy autonomy)
            {
                bool socials = gripSocials, interactions = gripInteractions;
                gripSocials = gripInteractions = false;
                try
                {
                    if (interactions) actor.EnableInteractions(InteractionsDisabledType.All);
                }
                finally
                {
                    try { if (socials) actor.EnableSocialsOnSim(); }
                    finally
                    {
                        if (autonomy != null) autonomy.DecrementAutonomyDisabled();
                    }
                }
            }

            private bool ReadGripFrame(out Matrix44 frame)
            {
                frame = new Matrix44();
                Vector3 right = new Vector3(Frame[0], Frame[1], Frame[2]);
                Vector3 up = new Vector3(Frame[3], Frame[4], Frame[5]);
                Vector3 at = new Vector3(right.y * up.z - right.z * up.y,
                    right.z * up.x - right.x * up.z, right.x * up.y - right.y * up.x);
                if (!(Math.Abs(GripDistance(right, Vector3.Zero) - 1f) < .001f &&
                      Math.Abs(GripDistance(up, Vector3.Zero) - 1f) < .001f &&
                      Math.Abs(GripDistance(at, Vector3.Zero) - 1f) < .001f)) return false;
                frame.right = new Vector4(right.x, right.y, right.z, 0f);
                frame.up = new Vector4(up.x, up.y, up.z, 0f);
                frame.at = new Vector4(at.x, at.y, at.z, 0f);
                return true;
            }

            private Matrix44 BlendGripRotation(Quaternion a, Quaternion b, float t)
            {
                // Use the short quaternion arc. Never interpolate matrix columns
                // independently: that can shear or flatten a turning actor.
                float dot = a.n*b.n + a.v.x*b.v.x + a.v.y*b.v.y + a.v.z*b.v.z;
                float u = 1f - t;
                if (dot < 0f) t = -t;
                Vector3 v = a.v*u + b.v*t;
                float n = a.n*u + b.n*t;
                float k = 1f / (float)Math.Sqrt(n*n + v.x*v.x + v.y*v.y + v.z*v.z);
                // SimIFace.MakeFromMatrix44 reads the hand axes as columns,
                // whereas ToMatrix writes rows (right.y - up.x versus -2*z*n).
                // Conjugate exactly once to round-trip the grip, also at t=1.
                return new Quaternion(-v.x*k, -v.y*k, -v.z*k, n*k).ToMatrix();
            }

            private void RememberStandingPose(Matrix44 frame)
            {
                // Keep the last well-defined heading when pointing straight up.
                float length = (float)Math.Sqrt(frame.at.x*frame.at.x + frame.at.z*frame.at.z);
                if (length < .1f) return;
                float x = frame.at.x / length, z = frame.at.z / length;
                gripStanding.right = new Vector4(z, 0f, -x, 0f);
                gripStanding.up = new Vector4(0f, 1f, 0f, 0f);
                gripStanding.at = new Vector4(x, 0f, z, 0f);
            }

            private void ApplyGripPose(Sim actor, Matrix44 frame, Vector3 feet)
            {
                // In pause, SetPosition must see a real change for TS3 to
                // refresh the visible actor. Transform first consumes that
                // change even though a readback then reports the correct pose.
                actor.SetPosition(feet);
                frame.pos = new Vector4(feet.x, feet.y, feet.z, 1f);
                actor.Transform = frame;
            }

            private void MoveInGrip(Vector3 hand, long now)
            {
                Matrix44 frame;
                if (!ReadGripFrame(out frame) || !AtWorldPoint(hand)) return;
                float t = EaseGrip((float)(now - gripStarted) / (gripBlendMs * TimeSpan.TicksPerMillisecond));
                if (t < 1f)
                    frame = BlendGripRotation(gripStartRotation, Quaternion.MakeFromMatrix44(frame), t);
                else if (gripRotationTick > 0 && now >= gripRotationTick)
                {
                    // Shortest-arc low-pass for irregular controller sampling.
                    // Keep contact exact, limit the angular error to about 3 degrees
                    // and discard history at acquisition, transfer or a long gap.
                    float milliseconds = (now - gripRotationTick) / (float)TimeSpan.TicksPerMillisecond;
                    if (milliseconds < 100f)
                    {
                        Quaternion q = Quaternion.MakeFromMatrix44(frame);
                        Quaternion a = gripFilteredRotation;
                        float dot = a.n*q.n + a.v.x*q.v.x + a.v.y*q.v.y + a.v.z*q.v.z;
                        float angle = 2f * (float)Math.Acos(Math.Min(1f, Math.Abs(dot)));
                        float lag = Math.Min((float)Math.Exp(-milliseconds / 31f), .052f / Math.Max(.052f, angle));
                        frame = BlendGripRotation(a, q, 1f - lag);
                    }
                }
                Vector3 up = new Vector3(frame.up.x, frame.up.y, frame.up.z);
                Vector3 feet = hand + (gripInitialContact - hand) * (1f - t) - up * gripHeight;
                if (!AtWorldPoint(feet)) return;
                float ground = World.GetTerrainHeight(feet.x, feet.z);
                if (!FiniteGrip(ground)) return;
                feet.y = Math.Max(feet.y, ground);
                feet = VisibleGripRoot(feet, ground);
                ApplyGripPose(heldSim, frame, feet);
                RememberStandingPose(frame);
                float[] sample = second ? SimGripPoseB : SimGripPose;
                sample[0] = feet.x; sample[1] = feet.y; sample[2] = feet.z;
                sample[3] = frame.right.x; sample[4] = frame.right.y; sample[5] = frame.right.z;
                sample[6] = frame.up.x; sample[7] = frame.up.y; sample[8] = frame.up.z;
                sample[9] = gripHeight;
                sample[25] = gripRenderLift;
                sample[10] = t;
                sample[24] = heldSim == Sim.ActiveActor ? 1f : 0f;
                if (t >= 1f)
                {
                    // A short sequence of vigorous tilts can prompt a stock
                    // reaction. Neither a slow turn nor a handoff counts.
                    if (gripRotationTick != 0 && now - gripRotationTick < TimeSpan.TicksPerSecond / 5)
                    {
                        float dt = (now - gripRotationTick) / (float)TimeSpan.TicksPerSecond;
                        gripRotationTravel = Math.Max(0f, gripRotationTravel - 1.8f * dt)
                                             + GripDistance(up, gripLastUp);
                        if (gripRotationTravel > 3.8f) gripReaction = true;
                    }
                    if (gripRotationTick == 0 || now - gripStrokeTick > TimeSpan.TicksPerMillisecond * 320)
                    {
                        gripAnchor = hand;
                        gripStroke = Vector3.Zero;
                        gripStrokeTick = now;
                        gripReversals = 0;
                    }
                    else
                    {
                        Vector3 delta = hand - gripAnchor;
                        float length = GripDistance(delta, Vector3.Zero);
                        if (length > .48f)
                        {
                            // Require three clear reversals. A long drag, a single
                            // jolt, or the pickup blend must not trigger a reaction.
                            Vector3 dir = delta * (1f / length);
                            float dot = gripStroke.x*dir.x + gripStroke.y*dir.y + gripStroke.z*dir.z;
                            if (dot < -.65f && ++gripReversals >= 3) gripReaction = true;
                            // Multiple samples along one long stroke must not
                            // erase a reversal. Reset only on a change of axis.
                            else if (dot >= -.65f && dot <= .65f) gripReversals = 0;
                            gripStroke = dir;
                            gripAnchor = hand;
                            gripStrokeTick = now;
                        }
                    }
                    gripFilteredRotation = Quaternion.MakeFromMatrix44(frame);
                    gripRotationTick = now;
                    gripLastUp = up;
                }
            }

            private bool TryGripLanding(Sim actor, Vector3 wanted, out Vector3 position)
            {
                position = wanted;
                if (!AtWorldPoint(wanted)) return false;
                wanted.y = World.GetTerrainHeight(wanted.x, wanted.z);
                if (!FiniteGrip(wanted.y)) return false;
                Lot requestedLot = LotManager.GetLotAtPoint(wanted);
                if (requestedLot == null) return false;
                // Infants cannot route home alone. Do not leave them off their
                // original lot. Retain the stock search for a suitable ground spot.
                if (actor.SimDescription.ToddlerOrBelow && requestedLot != LotManager.GetLotAtPoint(gripStartPosition))
                    return false;
                World.FindGoodLocationParams search = new World.FindGoodLocationParams(wanted);
                search.BooleanConstraints = FindGoodLocationBooleans.Routable;
                search.RequiredRoomID = 0;
                Vector3 forward;
                if (!GlobalFunctions.FindGoodLocation(actor, search, out position, out forward) ||
                    GripDistance(wanted, position) > 2.5f || !AtWorldPoint(position)) return false;
                Lot resolvedLot = LotManager.GetLotAtPoint(position);
                if (resolvedLot != requestedLot || !actor.IsPointInLotSafelyRoutable(resolvedLot, position))
                    return false;

                // The Stock lot test skips the corner route on the world lot. Ask
                // the game for an actual exit to the pickup area, even on open
                // terrain. Planning only: never enqueue or execute this route.
                if (GripDistance(position, gripStartPosition) < .75f) return true;
                Route route = actor.SimRoutingComponent.CreateRouteAsAdult();
                RadialRangeDestination exit = new RadialRangeDestination();
                exit.mCenterPoint = gripStartPosition;
                exit.mfMinRadius = 0f;
                exit.mfMaxRadius = 1f;
                route.AddDestination(exit);
                return route.PlanFromPoint(position).mType == RoutePlanResultType.Succeeded;
            }

            private bool AtGripDestination(Sim actor, Vector3 expected)
            {
                Vector3 feet = actor.Position;
                return AtWorldPoint(feet) && GripDistance(feet, expected) < .65f;
            }

            private enum GripFallback { Ordinary, Household, Outside, NewAction, NoInput }
            private GripFallback fallback;
            private int inputAge;
            private void FinishSimGrip(GripResult result, Vector3 position)
            {
                Sim actor = heldSim;
                Autonomy autonomy = heldAutonomy;
                bool react = gripReaction;
                gripReaction = false;
                heldSim = null;
                heldAutonomy = null;
                gripPlayerHousehold = null;
                tossStarted = 0;
                if (actor == null)
                {
                    Result = (int)result;
                    return;
                }
                try
                {
                    if (!actor.InWorld)
                    {
                        Result = (int)GripResult.Rejected;
                        return;
                    }
                    // Place first, then verify the same object. Ordinary drops
                    // and tracking loss do not need a reset or a queue change.
                    Matrix44 pose = result == GripResult.Placed ? gripStanding : gripOriginal;
                    ApplyGripPose(actor, pose, position);
                    if (result == GripResult.Placed && !AtGripDestination(actor, position))
                    {
                        result = GripResult.Restored;
                        position = gripStartPosition;
                        ApplyGripPose(actor, gripOriginal, position);
                    }
                    if (result == GripResult.SentHome || !AtGripDestination(actor, position))
                    {
                        actor.SetToResetAndSendHome();
                        result = GripResult.SentHome;
                    }
                    if (result == GripResult.Restored)
                        PublishRestoredGrip(actor.Transform,0);
                    Result = (int)result;
                }
                catch (ResetException) { throw; }
                catch
                {
                    if (actor.InWorld) actor.SetToResetAndSendHome();
                    throw;
                }
                finally { ReleaseGrip(actor, autonomy); }

                if (react && result == GripResult.Placed && actor.InWorld && actor.SimDescription.ChildOrAbove &&
                    actor.IsStandingIdle && actor.CurrentInteraction == null &&
                    actor.InteractionQueue != null && actor.InteractionQueue.Count == 0)
                {
                    try { actor.PlayReaction(ReactionTypes.Startled, ReactionSpeed.NowOrLater); }
                    catch (ResetException) { throw; }
                    catch (Exception e) { LastFailure = e.ToString(); }
                }
            }

            private ulong waitingActor;
            private int waitingWorld;
            private ulong waitingAction;
            private bool cancelWhenRunning;
            private Sim rejectedActor;
            private int rejectedReason;
            private long rejectedUntil;
            private void Reject(Sim actor,int reason)
            {
                rejectedActor = actor;
                rejectedReason = reason;
                rejectedUntil = DateTime.UtcNow.Ticks + TimeSpan.TicksPerMillisecond*350;
                PublishRestoredGrip(actor.Transform,reason);
            }

            private void PublishRestoredGrip(Matrix44 pose, int reason)
            {
                // Resolve optional game references before opening the write epoch.
                Vector3 parentPoint = new Vector3();
                bool carriedChild = false;
                float waiting = 0f;
                try
                {
                    if (reason == 1 && rejectedActor != null && rejectedActor.SimDescription != null &&
                        rejectedActor.SimDescription.ToddlerOrBelow)
                    {
                        Sim carrier = rejectedActor.Parent as Sim;
                        if (carrier != null && carrier.InWorld)
                        {
                            parentPoint = carrier.Position;
                            carriedChild = AtWorldPoint(parentPoint);
                        }
                    }
                    // Feedback layout only. The flight layout uses this field for lift.
                    waiting = reason == 4 && Sims3.Gameplay.Gameflow.CurrentGameSpeed ==
                        Sims3.SimIFace.Gameflow.GameSpeed.Pause ? 1f : 0f;
                    // Only the same interaction, marked as cancelling by Sims, can
                    // keep the pending grip alive through its stock exit animation.
                    if (reason == 4 && waiting == 0f && rejectedActor != null &&
                        waitingActor == rejectedActor.ObjectId.Value && waitingWorld == WorldSession)
                    {
                        InteractionInstance action = rejectedActor.CurrentInteraction;
                        if (action != null && action.Id == waitingAction &&
                            (action.Cancelled || rejectedActor.HasExitReason(ExitReason.UserCanceled)))
                            waiting = 2f;
                    }
                }
                catch (ResetException) { throw; }
                catch (Exception) { }
                float[] sample = second ? SimGripPoseB : SimGripPose;
                if (second) ++SimGripFlightEpochB;
                else ++SimGripFlightEpoch;
                sample[0] = pose.pos.x; sample[1] = pose.pos.y; sample[2] = pose.pos.z;
                sample[3] = pose.right.x; sample[4] = pose.right.y; sample[5] = pose.right.z;
                sample[6] = pose.up.x; sample[7] = pose.up.y; sample[8] = pose.up.z;
                sample[9] = carriedChild ? 1f : 0f;
                sample[10] = carriedChild ? parentPoint.x : 0f;
                sample[11] = carriedChild ? parentPoint.y : 0f;
                sample[12] = carriedChild ? parentPoint.z : 0f;
                // Only the restoration layout uses these two diagnostic fields.
                sample[13] = (float)fallback;
                sample[14] = inputAge;
                sample[22] = waiting;
                sample[23] = reason==0 ? 3f : 4f;
                sample[24] = reason; // publish the full feedback record in the same epoch
                if (second) ++SimGripFlightEpochB;
                else ++SimGripFlightEpoch;
            }

            internal void Restore()
            {
                if (heldSim != null) FinishSimGrip(GripResult.Restored, gripStartPosition);
                else Result = (int)GripResult.Rejected;
            }

            private void HandleSimGrip(GripOperation operation, ulong id, Vector3 hand, Household household, long now)
            {
                if (operation == GripOperation.Begin || operation == GripOperation.RetryBegin)
                {
                    Result = (int)GripResult.Rejected;
                    (second ? SimGripPoseB : SimGripPose)[23]=0f;
                    if (heldSim != null || id == 0 || !AtWorldPoint(hand)) return;
                    bool retry = operation == GripOperation.RetryBegin;
                    if (retry && (waitingActor != id || waitingWorld != WorldSession)) return;
                    if (!retry)
                    {
                        waitingActor = 0;
                        cancelWhenRunning = false;
                    }
                    Sim actor = Sims3.Gameplay.Abstracts.GameObject.GetObject<Sim>(new ObjectGuid(id));
                    if (actor == null || !actor.InWorld || AlreadyHeld(actor)) return;
                    // Rejection feedback uses the actual actor transform, just like
                    // a failed drop. No pose is applied to a rejected Sim.
                    if (!SafeBody(actor)) { Reject(actor,1); return; }
                    Lot lot = actor.LotCurrent;
                    if (lot == null || GripDistance(GripCenter(actor), hand)>2.1f ||
                        actor.Position.y - World.GetTerrainHeight(actor.Position.x,actor.Position.z)>.85f)
                    { Reject(actor,2); return; }
                    if (actor.Conversation != null || actor.InteractionsDisabled ||
                        actor.CarryingChildPosture != null || actor.CarryingPetPosture != null ||
                        actor.CurrentInteraction != null && actor.CurrentInteraction.IsSocialInteraction)
                    { Reject(actor,3); return; }
                    // A standing, cancellable solo action (e.g. using a phone) can
                    // temporarily disable socials. Let the game finish cancelling before
                    // rechecking posture, social eligibility and occupancy.
                    InteractionInstance current = actor.CurrentInteraction;
                    if (retry && current != null && current.Id != waitingAction)
                    { Reject(actor,4); return; }
                    if (current != null &&
                        (actor.IsRouting || actor.Posture is Sim.StandingPosture) &&
                        (!retry || cancelWhenRunning))
                    {
                        // Only cancel a solo task with no protected follower. Recheck on later UI yields.
                        InteractionQueue queue=actor.InteractionQueue;
                        if (queue==null || !actor.CurrentInteraction.CancellableByPlayer)
                        { Reject(actor,4); return; }
                        foreach (InteractionInstance task in queue.InteractionList)
                            if (task==null || !task.CancellableByPlayer || task.IsSocialInteraction)
                            { Reject(actor,4); return; }
                        waitingActor = id;
                        waitingWorld = WorldSession;
                        waitingAction = current.Id;
                        // The simulation cannot service an exit reason while paused.
                        // A released pinch must leave the paused task untouched.
                        cancelWhenRunning = Sims3.Gameplay.Gameflow.CurrentGameSpeed ==
                            Sims3.SimIFace.Gameflow.GameSpeed.Pause;
                        if (!cancelWhenRunning) queue.CancelAllInteractions();
                    }
                    // After one cancellation only poll. Never cancel a replacement
                    // action or a protected follower that arrived during the wait.
                    if (waitingActor == id && (!CanGrip(actor) || actor.InteractionQueue == null ||
                        actor.InteractionQueue.RunningInteraction != null || actor.InteractionQueue.Count != 0))
                    {
                        Reject(actor,4);
                        Result=(int)GripResult.Waiting;
                        return;
                    }
                    if (!CanGrip(actor)) { Reject(actor,actor.CurrentInteraction==null?1:4);return; }
                    if (!actor.CanBeSocializedWith) { Reject(actor,3); return; }
                    if ((waitingActor != id && !ClearPlannedActions(actor)) ||
                        !CanGrip(actor) || AlreadyHeld(actor)) { Reject(actor,4);return; }
                    waitingActor = 0;
                    gripReaction = false;
                    gripRotationTravel = 0f;
                    gripRotationTick = 0;
                    float[] sample = second ? SimGripPoseB : SimGripPose;
                    sample[10] = sample[23] = 0f;
                    gripBlendMs = 180f;
                    gripRenderLift = 0f;
                    gripStartPosition = actor.Position;
                    gripOriginal = gripStanding = actor.Transform;
                    gripStartRotation = Quaternion.MakeFromMatrix44(gripOriginal);
                    gripStarted = now;
                    SimDescription sim = actor.SimDescription;
                    // A free toddler on the ground uses a seated idle. Keep the
                    // pinch on the chest, below the face in that posture.
                    gripHeight = sim.Baby ? .14f : sim.Toddler ? .28f : sim.Child ? .98f : sim.Teen ? 1.25f : 1.334f;
                    gripInitialContact = gripStartPosition + new Vector3(0f, gripHeight, 0f);
                    heldAutonomy = actor.Autonomy;
                    heldAutonomy.IncrementAutonomyDisabled();
                    heldSim = actor;
                    ProtectGrip(actor);
                    gripPlayerHousehold = household;
                    gripLastInput = now;
                    fallback = GripFallback.Ordinary;
                    inputAge = 0;
                    Result = (int)GripResult.Held;
                    return;
                }

                if (heldSim == null || heldSim.ObjectId.Value != id) return;
                if (operation == GripOperation.Cancel)
                {
                    FinishSimGrip(GripResult.Restored, gripStartPosition);
                    return;
                }
                if (tossStarted != 0) return;
                if (operation == GripOperation.Transfer)
                {
                    // Begin from the live pose. Retain the same actor, original
                    // recovery point and ownership of the gameplay locks.
                    Matrix44 pose = heldSim.Transform;
                    gripStartRotation = Quaternion.MakeFromMatrix44(pose);
                    gripInitialContact = GripFeet() + new Vector3(pose.up.x, pose.up.y, pose.up.z) * gripHeight;
                    gripStarted = now;
                    (second ? SimGripPoseB : SimGripPose)[10] = 0f;
                    gripBlendMs = 140f;
                    gripRotationTick = 0;
                }
                if (operation == GripOperation.Move || operation == GripOperation.Transfer)
                {
                    gripLastInput = now;
                    MoveInGrip(hand, now);
                    return;
                }

                // Place below the pinch, not below the swung-out feet.
                Vector3 target = hand;
                if (operation == GripOperation.Place && now - gripStarted < 180 * TimeSpan.TicksPerMillisecond)
                    target = heldSim.Position;

                Vector3 placement;
                if (operation == GripOperation.Toss && !AtWorldPoint(target))
                {
                    FinishSimGrip(GripResult.SentHome, gripStartPosition);
                    return;
                }
                Vector3 travel = target - gripStartPosition;
                travel.y = 0f;
                if ((operation == GripOperation.Toss && GripDistance(travel, Vector3.Zero) > MaxThrowRange) ||
                    !TryGripLanding(heldSim, target, out placement))
                {
                    FinishSimGrip(GripResult.Restored, gripStartPosition);
                    return;
                }
                // The planner can yield to the game. A save or world change
                // during that yield must not restart a cancelled flight.
                if (heldSim == null || heldSim.ObjectId.Value != id) return;
                tossOrigin = GripFeet();
                gripReleaseRotation = Quaternion.MakeFromMatrix44(heldSim.Transform);
                gripLandingRotation = Quaternion.MakeFromMatrix44(gripStanding);
                float drop = Math.Max(0f, tossOrigin.y - placement.y);
                if (operation == GripOperation.Place && drop < .55f && heldSim.Transform.up.y > .97f)
                {
                    FinishSimGrip(GripResult.Placed, placement);
                    return;
                }
                bool throwing = operation == GripOperation.Toss;
                float distance = GripDistance(tossOrigin, placement);
                if (throwing && distance >= 2f) gripReaction = true;
                flightLift = throwing ? Math.Min(3f, distance * .19f) : drop * .25f;
                float milliseconds = throwing ? Math.Min(720f, 260f + 32f * distance)
                    : Math.Max(180f, Math.Min(460f, 190f * (float)Math.Sqrt(drop)));
                flightDuration = (long)(milliseconds * TimeSpan.TicksPerMillisecond);
                tossStarted = DateTime.UtcNow.Ticks;
                tossEnd = placement;
                Result = (int)GripResult.Tossing;
            }

            private Vector3 FlightPoint(float progress)
            {
                Vector3 point = tossOrigin + (tossEnd - tossOrigin) * progress;
                point.y += 4f * flightLift * progress * (1f - progress);
                return point;
            }

            // Stream the confirmed Stock root and one short segment of the
            // already approved path for stereo interpolation. Never apply
            // the endpoint to the actor here. Sequence stays fixed in flight.
            private void PublishFlight(Matrix44 pose, Vector3 point, float progress, long now)
            {
                float[] sample = second ? SimGripPoseB : SimGripPose;
                float duration = flightDuration / (float)TimeSpan.TicksPerMillisecond;
                float end = Math.Min(1f, progress + 72f / duration);
                Vector3 next = FlightPoint(end);
                Matrix44 target = BlendGripRotation(gripReleaseRotation, gripLandingRotation, EaseGrip(end));
                bool selected = heldSim == Sim.ActiveActor;
                if (second) ++SimGripFlightEpochB;
                else ++SimGripFlightEpoch;
                sample[0] = point.x; sample[1] = point.y; sample[2] = point.z;
                sample[3] = pose.right.x; sample[4] = pose.right.y; sample[5] = pose.right.z;
                sample[6] = pose.up.x; sample[7] = pose.up.y; sample[8] = pose.up.z;
                sample[9] = gripHeight;
                sample[10] = 0f;
                sample[11] = next.x; sample[12] = next.y; sample[13] = next.z;
                sample[14] = target.right.x; sample[15] = target.right.y; sample[16] = target.right.z;
                sample[17] = target.up.x; sample[18] = target.up.y; sample[19] = target.up.z;
                sample[20] = (end - progress) * duration;
                sample[21] = (float)(((now - 621355968000000000L) / TimeSpan.TicksPerMillisecond) & 65535L);
                sample[22] = flightLift * (end - progress) * (end - progress);
                sample[25] = gripRenderLift;
                sample[23] = 2f; // flight layout version
                sample[24] = selected ? 1f : 0f;
                if (second) ++SimGripFlightEpochB;
                else ++SimGripFlightEpoch;
            }

            internal void Tick(Household household, long now)
            {
                int sequence = second ? SimGripSequenceB : SimGripSequence;
                if (rejectedActor != null)
                {
                    if (household == null || now >= rejectedUntil ||
                        sequence != (second ? SimGripAcknowledgedB : SimGripAcknowledged) ||
                        !rejectedActor.InWorld || rejectedActor.ObjectId.Value != (second ? SimGripActorB : SimGripActor))
                        rejectedActor = null;
                    else PublishRestoredGrip(rejectedActor.Transform,rejectedReason);
                }
                try
                {
                    if (heldSim != null)
                    {
                        fallback = household == null || gripPlayerHousehold != household ? GripFallback.Household :
                            !heldSim.InWorld ? GripFallback.Outside :
                            heldSim.CurrentInteraction != null ? GripFallback.NewAction :
                            tossStarted == 0 && now - gripLastInput > GripLease ? GripFallback.NoInput :
                            GripFallback.Ordinary;
                        if (fallback != GripFallback.Ordinary)
                        {
                            inputAge = (int)Math.Min(60000L, Math.Max(0L, now - gripLastInput) / TimeSpan.TicksPerMillisecond);
                            FinishSimGrip(GripResult.Restored, gripStartPosition);
                        }
                    }

                    if (sequence != (second ? SimGripAcknowledgedB : SimGripAcknowledged))
                    {
                        if (household != null && (second ? SimGripWorldB : SimGripWorld) == WorldSession)
                            HandleSimGrip((GripOperation)(second ? SimGripOperationB : SimGripOperation),
                                second ? SimGripActorB : SimGripActor, second ?
                                new Vector3(SimGripXB, SimGripYB, SimGripZB) :
                                new Vector3(SimGripX, SimGripY, SimGripZ), household, now);
                        else
                            Result = (int)GripResult.Rejected;
                    }

                    if (heldSim != null && tossStarted != 0)
                    {
                        float progress = Math.Max(0f, (float)(now - tossStarted) / flightDuration);
                        if (progress >= 1f)
                            FinishSimGrip(GripResult.Placed, tossEnd);
                        else
                        {
                            Vector3 point = FlightPoint(progress);
                            if (AtWorldPoint(point))
                            {
                                Matrix44 pose = BlendGripRotation(gripReleaseRotation, gripLandingRotation, EaseGrip(progress));
                                point = VisibleGripRoot(point, World.GetTerrainHeight(point.x,point.z));
                                ApplyGripPose(heldSim, pose, point);
                            PublishFlight(pose, point, progress, Math.Max(now, tossStarted));
                            }
                            else
                                FinishSimGrip(GripResult.SentHome, gripStartPosition);
                        }
                    }
                }
                catch (ResetException) { Restore(); throw; }
                catch (Exception e)
                {
                    try { Restore(); }
                    catch { }
                    LastFailure = e.ToString();
                    Result = (int)GripResult.Rejected;
                }
                finally
                {
                    if (second) SimGripAcknowledgedB = sequence;
                    else SimGripAcknowledged = sequence;
                }
            }
        }
    }
}
