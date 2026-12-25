using System.Diagnostics;
using System.Runtime.InteropServices;

[ComImport, Guid("72A22D78-CDE4-431D-B8CC-843A71199B6D"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface IActivateOperation {
    [PreserveSig] int GetActivateResult(out int activationHr,out IntPtr activatedInterface);
}
[ComVisible(true), Guid("41D949AB-9862-444A-80F6-C261334DA5EB"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
public interface IActivationCallback {
    [PreserveSig] int ActivateCompleted(IntPtr operation);
}
[ComVisible(true), Guid("94EA2B94-E9CC-49E0-C0FF-EE64CA8F5B90"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
public interface IAgileMarker {}
[ComVisible(true),ClassInterface(ClassInterfaceType.None)]
public sealed class ActivationCallback : IActivationCallback, IAgileMarker {
    internal readonly TaskCompletionSource<object> Done=new(TaskCreationOptions.RunContinuationsAsynchronously);
    public int ActivateCompleted(IntPtr operation) {
        IntPtr activated=IntPtr.Zero;
        try {
            if(operation==IntPtr.Zero)throw new InvalidOperationException("Activation callback has no operation.");
            var op=(IActivateOperation)Marshal.GetObjectForIUnknown(operation);
            try {
                Marshal.ThrowExceptionForHR(op.GetActivateResult(out int activationHr,out activated));
                Marshal.ThrowExceptionForHR(activationHr);
                if(activated==IntPtr.Zero)throw new InvalidOperationException("No activation result.");
                Done.TrySetResult(Marshal.GetObjectForIUnknown(activated));
            } finally {Marshal.ReleaseComObject(op);}
        }catch(Exception ex){Done.TrySetException(ex);}
        finally{if(activated!=IntPtr.Zero)Marshal.Release(activated);}
        return 0;
    }
}
[StructLayout(LayoutKind.Sequential)]
struct ActivationParams { public uint ActivationType,TargetPid,Mode; }
[StructLayout(LayoutKind.Sequential)]
struct NativeBlob { public uint Size; public IntPtr Data; }
[StructLayout(LayoutKind.Sequential)]
struct BlobVariant { public ushort Vt,R1,R2,R3; public NativeBlob Blob; }
[StructLayout(LayoutKind.Sequential,Pack=2)]
struct WavePcm { public ushort Tag,Channels; public uint Rate,Avg; public ushort Align,Bits,Extra; }

partial class Program {
    const uint AutoConvertPcm=0x80000000;
    const string ProcessDevice=@"VAD\Process_Loopback";
    [DllImport("Mmdevapi.dll",CharSet=CharSet.Unicode,ExactSpelling=true)]
    static extern int ActivateAudioInterfaceAsync(string devicePath,ref Guid iid,IntPtr parameters,
        [MarshalAs(UnmanagedType.Interface)] IActivationCallback callback,out IntPtr operation);
    static WavePcm ProcessFormat()=>new(){Tag=1,Channels=2,Rate=44100,Avg=176400,Align=4,Bits=16,Extra=0};
    static IAudioClient ActivateProcess(int pid,int timeoutMs) {
        var a=new ActivationParams{ActivationType=1,TargetPid=checked((uint)pid),Mode=0}; // include process tree ONLY
        IntPtr ap=Marshal.AllocCoTaskMem(Marshal.SizeOf<ActivationParams>());
        IntPtr vp=Marshal.AllocCoTaskMem(Marshal.SizeOf<BlobVariant>());
        IntPtr op=IntPtr.Zero; bool pending=false;
        var cb=new ActivationCallback();
        try {
            Marshal.StructureToPtr(a,ap,false);
            var pv=new BlobVariant{Vt=65,Blob=new NativeBlob{Size=(uint)Marshal.SizeOf<ActivationParams>(),Data=ap}};
            Marshal.StructureToPtr(pv,vp,false);
            var iid=typeof(IAudioClient).GUID;
            Check(ActivateAudioInterfaceAsync(ProcessDevice,ref iid,vp,cb,out op),"ActivateAudioInterfaceAsync process");
            pending=true;
            if(!cb.Done.Task.Wait(timeoutMs))throw new TimeoutException("Process activation timed out; no capture started.");
            pending=false;
            var result=cb.Done.Task.GetAwaiter().GetResult();
            return (IAudioClient)result;
        } catch(AggregateException ex) {
            pending=false;
            throw new InvalidOperationException("Process activation callback failed: "+ex.GetBaseException().Message,ex.GetBaseException());
        } finally {
            if(op!=IntPtr.Zero)Marshal.Release(op);
            // If timed out, retain parameter storage until one-shot executable exits:
            // no stream was started, and native code might still complete.
            if(!pending){Marshal.FreeCoTaskMem(vp);Marshal.FreeCoTaskMem(ap);}
            GC.KeepAlive(cb);
        }
    }
    static List<(int Pid,string Name,long StartTicks)> EligibleProcesses() {
        int session=Process.GetCurrentProcess().SessionId;
        var items=new List<(int Pid,string Name,long StartTicks)>();
        foreach(var p in Process.GetProcesses()) {
            using(p) {
                try {
                    if(p.Id!=Environment.ProcessId && p.SessionId==session && !p.HasExited)
                        items.Add((p.Id,p.ProcessName,p.StartTime.ToUniversalTime().Ticks));
                }catch(InvalidOperationException){}catch(System.ComponentModel.Win32Exception){}
            }
        }
        items.Sort((a,b)=>{int c=string.Compare(a.Name,b.Name,StringComparison.OrdinalIgnoreCase);return c==0?a.Pid.CompareTo(b.Pid):c;});
        return items;
    }
    static int ListProcesses() {
        var items=EligibleProcesses();
        for(int i=0;i<items.Count;i++) Console.WriteLine($"[{i+1}] {items[i].Name}  PID {items[i].Pid}");
        return 0;
    }
    static int ProbeSelfActivation() {
        IAudioClient? client=null;
        try {
            Console.WriteLine($"ACTIVATION ONLY own PID {Environment.ProcessId}; no Initialize, Start, capture or playback.");
            client=ActivateProcess(Environment.ProcessId,10000);
            Console.WriteLine("PASS ActivateAudioInterfaceAsync own PID; IAudioClient obtained, not initialized or started.");
            return 0;
        } finally { Release(client); }
    }
    static int ProcessInteractive() {
        if(Console.IsInputRedirected) { Console.Error.WriteLine("Interactive mode requires a human-controlled console.");return 2; }
        var items=EligibleProcesses();
        if(items.Count==0){Console.Error.WriteLine("No eligible processes.");return 1;}
        for(int i=0;i<items.Count;i++) Console.WriteLine($"[{i+1}] {items[i].Name}  PID {items[i].Pid}");
        Console.Write("Choose the separate authorized test application (Enter cancels): ");
        string? answer=Console.ReadLine();
        if(string.IsNullOrWhiteSpace(answer))return 0;
        if(!int.TryParse(answer,out int index)||index<1||index>items.Count){Console.Error.WriteLine("Invalid process selection.");return 2;}
        var selected=items[index-1];
        Console.Write("Duration in seconds (1..3600, Enter cancels): ");
        answer=Console.ReadLine();
        if(string.IsNullOrWhiteSpace(answer))return 0;
        if(!int.TryParse(answer,out int seconds)||seconds<1||seconds>3600){Console.Error.WriteLine("Invalid duration.");return 2;}
        Console.WriteLine($"Selected {selected.Name} PID {selected.Pid} and descendants for {seconds}s. Authorized non-musical test material only. Do NOT select Dot/browser carrying the call. Metrics only.");
        Console.Write("Type MEDIR to authorize, anything else cancels: ");
        if(!string.Equals(Console.ReadLine()?.Trim(),"MEDIR",StringComparison.Ordinal)){Console.WriteLine("Cancelled; no capture.");return 0;}
        using var target=Process.GetProcessById(selected.Pid);
        if(target.HasExited||target.StartTime.ToUniversalTime().Ticks!=selected.StartTicks)throw new InvalidOperationException("Target exited/changed; no capture.");
        // Pin identity with a process handle. The selected process must stay alive.
        _=target.SafeHandle;
        return CaptureProcess(target,seconds);
    }
    static unsafe int CaptureProcess(Process target,int seconds) {
        IAudioClient? client=null; IAudioCaptureClient? cap=null;
        IntPtr fmtPtr=IntPtr.Zero; bool started=false; int stop=0;
        using var wake=new EventWaitHandle(false,EventResetMode.AutoReset);
        ConsoleCancelEventHandler handler=(_,e)=>{e.Cancel=true;Interlocked.Exchange(ref stop,1);wake.Set();};
        Console.CancelKeyPress+=handler;
        try {
            client=ActivateProcess(target.Id,10000);
            if(Volatile.Read(ref stop)!=0||target.HasExited){Console.WriteLine("Cancelled or target exited before stream start.");return 0;}
            var native=ProcessFormat();
            fmtPtr=Marshal.AllocCoTaskMem(Marshal.SizeOf<WavePcm>());Marshal.StructureToPtr(native,fmtPtr,false);
            var f=Format.Read(fmtPtr);
            Check(client.Initialize(0,Loopback|EventCallback|AutoConvertPcm,0,0,fmtPtr,IntPtr.Zero),"Initialize process loopback (PCM16 44.1k)");
            Check(client.SetEventHandle(wake.SafeWaitHandle.DangerousGetHandle()),"SetEventHandle");
            var iid=typeof(IAudioCaptureClient).GUID;
            Check(client.GetService(ref iid,out var obj),"GetService capture");
            cap=(IAudioCaptureClient)obj;
            if(Volatile.Read(ref stop)!=0||target.HasExited){Console.WriteLine("Cancelled or target exited before stream start.");return 0;}
            Console.WriteLine($"PROCESS CAPTURE {target.ProcessName} PID {target.Id} and descendants; 44100 Hz stereo PCM16; metrics only. Ctrl+C stops.");
            Check(client.Start(),"Start process loopback");started=true;
            var clock=Stopwatch.StartNew();long report=500,lastPacket=-1,totalFrames=0,totalPackets=0,totalDisc=0,totalErrors=0;ulong? latestQpc=null;
            var meter=new Meter();
            while(clock.ElapsedMilliseconds<seconds*1000L&&Volatile.Read(ref stop)==0) {
                wake.WaitOne(50);
                if(Volatile.Read(ref stop)!=0)break;
                if(target.HasExited)throw new InvalidOperationException("Target exited; stopped, no automatic switch.");
                Check(cap.GetNextPacketSize(out uint n),"Process GetNextPacketSize");
                while(n>0&&Volatile.Read(ref stop)==0&&clock.ElapsedMilliseconds<seconds*1000L) {
                    int hr=cap.GetBuffer(out var ptr,out var frames,out var flags,out _,out var stamp);
                    Check(hr,"Process GetBuffer");
                    if(hr==BufferEmpty)break;
                    if(frames==0){Check(cap.ReleaseBuffer(0),"ReleaseBuffer empty");break;}
                    try {
                        var bytes=(flags&2)!=0?ReadOnlySpan<byte>.Empty:new ReadOnlySpan<byte>((void*)ptr,checked((int)(frames*f.Align)));
                        meter.Read(bytes,f,frames,flags);
                        lastPacket=clock.ElapsedMilliseconds;latestQpc=ValidStamp(stamp,flags);
                    }finally{Check(cap.ReleaseBuffer(frames),"Process ReleaseBuffer");}
                    Check(cap.GetNextPacketSize(out n),"Process GetNextPacketSize");
                }
                long now=clock.ElapsedMilliseconds;
                if(now>=report) {
                    totalFrames+=meter.Frames;totalPackets+=meter.Packets;totalDisc+=meter.Discontinuities;totalErrors+=meter.TimestampErrors;
                    string age=lastPacket<0?"n/a":(now-lastPacket).ToString();
                    double? qpcDelta=latestQpc.HasValue?(QpcNow100ns()-latestQpc.Value)/10000:null;
                    string qpc=qpcDelta.HasValue?qpcDelta.Value.ToString("F1"):"n/a"; // signed offset, not transport latency
                    Console.WriteLine($"t={now/1000.0:F1}s packets={meter.Packets} frames={meter.Frames} rms_dbfs={(meter.Samples>0?Db(meter.RMS):"n/a")} peak_dbfs={(meter.Samples>0?Db(meter.Peak):"n/a")} silent_packets={meter.SilentPackets} disc={meter.Discontinuities} timestamp_errors={meter.TimestampErrors} bad_samples={meter.BadSamples} last_packet_ms={age} qpc_offset_ms={qpc}");
                    meter=new Meter();report=now+500;
                }
            }
            Console.WriteLine($"STOP packets={totalPackets+meter.Packets} frames={totalFrames+meter.Frames} discontinuities={totalDisc+meter.Discontinuities} timestamp_errors={totalErrors+meter.TimestampErrors}");
            return 0;
        } finally {
            Console.CancelKeyPress-=handler;
            if(started&&client!=null){int hr=client.Stop();if(hr<0)Console.Error.WriteLine($"Stop HRESULT 0x{hr:X8}");}
            Release(cap);Release(client);if(fmtPtr!=IntPtr.Zero)Marshal.FreeCoTaskMem(fmtPtr);
        }
    }
    static int ProcessSelfTest() {
        Assert(Marshal.SizeOf<ActivationParams>()==12&&Marshal.OffsetOf<ActivationParams>("TargetPid").ToInt32()==4&&Marshal.OffsetOf<ActivationParams>("Mode").ToInt32()==8,"process activation layout");
        Assert(Marshal.OffsetOf<BlobVariant>("Blob").ToInt32()==8&&Marshal.OffsetOf<NativeBlob>("Data").ToInt32()==IntPtr.Size&&Marshal.SizeOf<BlobVariant>()==(IntPtr.Size==8?24:16),"PROPVARIANT VT_BLOB layout");
        Assert(Marshal.SizeOf<WavePcm>()==18&&ProcessFormat().Avg==176400,"explicit format layout");
        var cb=new ActivationCallback();
        IntPtr unk=Marshal.GetIUnknownForObject(cb);IntPtr agile=IntPtr.Zero;IntPtr callback=IntPtr.Zero;
        try {
            Guid agileIid=typeof(IAgileMarker).GUID,cbIid=typeof(IActivationCallback).GUID;
            Assert(Marshal.QueryInterface(unk,in agileIid,out agile)==0&&agile!=IntPtr.Zero,"callback IAgileObject QI (no audio)");
            Assert(Marshal.QueryInterface(unk,in cbIid,out callback)==0&&callback!=IntPtr.Zero,"callback interface QI (no audio)");
        }finally{if(callback!=IntPtr.Zero)Marshal.Release(callback);if(agile!=IntPtr.Zero)Marshal.Release(agile);Marshal.Release(unk);}
        var failed=new ActivationCallback(); Assert(failed.ActivateCompleted(IntPtr.Zero)==0 && failed.Done.Task.IsFaulted,"callback failure propagated"); Console.WriteLine("Process selftest only: no activation, no audio devices, no capture.");
        return 0;
    }
}


