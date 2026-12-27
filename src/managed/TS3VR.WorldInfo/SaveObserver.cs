namespace TS3VR.WorldInfo {
// Exact transparent forwarding of the installed Stock service. Only a successful
// native SaveGame return (0) publishes a presentation-save receipt.
internal sealed class SaveObserver : Sims3.SimIFace.ILoadSaveManager {
readonly Sims3.SimIFace.ILoadSaveManager stock;
public SaveObserver(Sims3.SimIFace.ILoadSaveManager value){stock=value;}
public event Sims3.SimIFace.ObjectGroupCreatedHandler ObjectGroupCreated { add {stock.ObjectGroupCreated += value;} remove {stock.ObjectGroupCreated -= value;} }
public event Sims3.SimIFace.ObjectGroupDestroyedHandler ObjectGroupDestroyed { add {stock.ObjectGroupDestroyed += value;} remove {stock.ObjectGroupDestroyed -= value;} }
public event Sims3.SimIFace.ObjectGroupLoadedHandler ObjectGroupLoaded { add {stock.ObjectGroupLoaded += value;} remove {stock.ObjectGroupLoaded -= value;} }
public event Sims3.SimIFace.ObjectGroupSavingHandler ObjectGroupSaving { add {stock.ObjectGroupSaving += value;} remove {stock.ObjectGroupSaving -= value;} }
public event Sims3.SimIFace.ObjectGroupsPreLoadHandler ObjectGroupsPreLoad { add {stock.ObjectGroupsPreLoad += value;} remove {stock.ObjectGroupsPreLoad -= value;} }
public event Sims3.SimIFace.ObjectGroupsPostLoadHandler ObjectGroupsPostLoad { add {stock.ObjectGroupsPostLoad += value;} remove {stock.ObjectGroupsPostLoad -= value;} }
public event Sims3.SimIFace.ObjectStackLoadFailedHandler ObjectStackLoadFailed { add {stock.ObjectStackLoadFailed += value;} remove {stock.ObjectStackLoadFailed -= value;} }
public Sims3.SimIFace.LoadSaveFileInfo CreateLoadSaveFileInfo(System.String p0) {return stock.CreateLoadSaveFileInfo(p0);}
public System.UInt32 SaveGame(Sims3.SimIFace.LoadSaveFileInfo p0,System.Boolean p1) {Bridge.StopSimGripBeforeSave(); uint result=stock.SaveGame(p0,p1); if(result==0) {try {Bridge.Saved(p0.ID);}catch {}} return result;}
public System.UInt32 SaveTravel() {Bridge.StopSimGripBeforeSave(); return stock.SaveTravel();}
public System.Boolean SaveWorld() {Bridge.StopSimGripBeforeSave(); return stock.SaveWorld();}
public void ResetSaveLocation() {stock.ResetSaveLocation();}
public System.UInt64 GetCurrentGameGuid() {return stock.GetCurrentGameGuid();}
public Sims3.SimIFace.LoadSaveFileInfo GetCurrentSaveGameInfo() {return stock.GetCurrentSaveGameInfo();}
public System.String GetLoadSaveFileInfoID(System.UInt32 p0) {return stock.GetLoadSaveFileInfoID(p0);}
public System.Boolean ReleaseLoadSaveFileInfoHandle(System.UInt32 p0) {return stock.ReleaseLoadSaveFileInfoHandle(p0);}
public Sims3.SimIFace.IScriptObjectGroup GetGlobalObjectGroup() {return stock.GetGlobalObjectGroup();}
public Sims3.SimIFace.IScriptObjectGroup GetObjectGroup(Sims3.SimIFace.ObjectGuid p0) {return stock.GetObjectGroup(p0);}
public Sims3.SimIFace.IPersistClassDB CreatePersistClassDB() {return stock.CreatePersistClassDB();}
public System.Boolean ChecksumMethodTest(System.RuntimeMethodHandle p0,out System.UInt32 p1) {return stock.ChecksumMethodTest(p0,out p1);}
public System.UInt32 NativeRead(System.Int32 p0) {return stock.NativeRead(p0);}
public System.Int32 NativeWrite(System.UInt32 p0) {return stock.NativeWrite(p0);}
public System.String TestTaskSave(Sims3.SimIFace.ObjectGuid p0) {return stock.TestTaskSave(p0);}
public System.UInt32 SaveChallengeData(System.String p0,System.String p1) {return stock.SaveChallengeData(p0,p1);}
public System.String LoadChallengeData(System.String p0) {return stock.LoadChallengeData(p0);}
public System.UInt32 SavePassportData(System.String p0,System.String p1) {return stock.SavePassportData(p0,p1);}
public System.String LoadPassportData(System.String p0) {return stock.LoadPassportData(p0);}
}}
