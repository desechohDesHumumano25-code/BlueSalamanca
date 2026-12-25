using System.Diagnostics;
using System.Runtime.InteropServices;

[ComImport, Guid("A95664D2-9614-4F35-A746-DE8DB63617E6"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface IDeviceEnumerator {
    [PreserveSig] int EnumAudioEndpoints(int flow,uint state,out IDeviceCollection collection);
    [PreserveSig] int GetDefaultAudioEndpoint(int flow,int role,out IDevice device);
    [PreserveSig] int GetDevice([MarshalAs(UnmanagedType.LPWStr)] string id,out IDevice device);
    [PreserveSig] int RegisterEndpointNotificationCallback(IntPtr callback);
    [PreserveSig] int UnregisterEndpointNotificationCallback(IntPtr callback);
}
[ComImport, Guid("0BD7A1BE-7A1A-44DB-8397-CC5392387B5E"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface IDeviceCollection {
    [PreserveSig] int GetCount(out uint count);
    [PreserveSig] int Item(uint index,out IDevice device);
}
[ComImport, Guid("D666063F-1587-4E43-81F1-B948E807363F"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface IDevice {
    [PreserveSig] int Activate(ref Guid iid,uint context,IntPtr activationParams,[MarshalAs(UnmanagedType.IUnknown)] out object obj);
    [PreserveSig] int OpenPropertyStore(uint access,out IPropertyStore store);
    [PreserveSig] int GetId([MarshalAs(UnmanagedType.LPWStr)] out string id);
    [PreserveSig] int GetState(out uint state);
}
[ComImport, Guid("1BE09788-6894-4089-8586-9A2A6C265AC5"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface IEndpoint { [PreserveSig] int GetDataFlow(out int flow); }
[StructLayout(LayoutKind.Sequential)] struct PropertyKey { public Guid fmtid; public uint pid; }
[StructLayout(LayoutKind.Sequential)] struct PropVariant { public ushort vt,r1,r2,r3; public IntPtr ptr,extra; }
[ComImport, Guid("886D8EEB-8CF2-4446-8D02-CDBA1DBDCF99"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface IPropertyStore {
    [PreserveSig] int GetCount(out uint count);
    [PreserveSig] int GetAt(uint index,out PropertyKey key);
    [PreserveSig] int GetValue(ref PropertyKey key,out PropVariant value);
    [PreserveSig] int SetValue(ref PropertyKey key,ref PropVariant value);
    [PreserveSig] int Commit();
}
[ComImport, Guid("1CB9AD4C-DBFA-4c32-B178-C2F568A703B2"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface IAudioClient {
    [PreserveSig] int Initialize(int shareMode,uint flags,long duration,long period,IntPtr format,IntPtr session);
    [PreserveSig] int GetBufferSize(out uint frames);
    [PreserveSig] int GetStreamLatency(out long latency);
    [PreserveSig] int GetCurrentPadding(out uint frames);
    [PreserveSig] int IsFormatSupported(int mode,IntPtr fmt,out IntPtr closest);
    [PreserveSig] int GetMixFormat(out IntPtr fmt);
    [PreserveSig] int GetDevicePeriod(out long defaultPeriod,out long minimumPeriod);
    [PreserveSig] int Start();
    [PreserveSig] int Stop();
    [PreserveSig] int Reset();
    [PreserveSig] int SetEventHandle(IntPtr handle);
    [PreserveSig] int GetService(ref Guid iid,[MarshalAs(UnmanagedType.IUnknown)] out object obj);
}
[ComImport, Guid("C8ADBD64-E71E-48a0-A4DE-185C395CD317"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface IAudioCaptureClient {
    [PreserveSig] int GetBuffer(out IntPtr data,out uint frames,out uint flags,out ulong devicePosition,out ulong qpc100ns);
    [PreserveSig] int ReleaseBuffer(uint frames);
    [PreserveSig] int GetNextPacketSize(out uint frames);
}

readonly record struct Format(int Channels,int Rate,int Bits,int Align,bool Float) {
    public int Bytes => Bits/8;
    public static Format Read(IntPtr p) {
        int tag=(ushort)Marshal.ReadInt16(p,0), ch=(ushort)Marshal.ReadInt16(p,2), rate=Marshal.ReadInt32(p,4);
        int align=(ushort)Marshal.ReadInt16(p,12), bits=(ushort)Marshal.ReadInt16(p,14);
        if(tag==0xfffe) {
            if((ushort)Marshal.ReadInt16(p,16)<22) throw new NotSupportedException("Invalid EXTENSIBLE.");
            var subtype=Marshal.PtrToStructure<Guid>(p+24);
            if(subtype==new Guid("00000003-0000-0010-8000-00AA00389B71")) tag=3;
            else if(subtype==new Guid("00000001-0000-0010-8000-00AA00389B71")) tag=1;
            else throw new NotSupportedException("Unsupported subtype: "+subtype);
            int validBits=(ushort)Marshal.ReadInt16(p,18);
            if(validBits<1 || validBits>bits) throw new NotSupportedException("Invalid valid bits.");
        }
        if(ch<1 || rate<1 || align!=ch*(bits/8) || !((tag==3 && bits==32)||(tag==1 && bits is 8 or 16 or 24 or 32))) throw new NotSupportedException("Unsupported mix format.");
        return new Format(ch,rate,bits,align,tag==3);
    }
}
sealed class Meter {
    public long Packets,Frames,Samples,SilentPackets,Discontinuities,TimestampErrors,BadSamples;
    public double SumSquares,Peak;
    public void Read(ReadOnlySpan<byte> bytes,Format fmt,uint frames,uint flags) {
        Packets++; Frames+=frames; long n=(long)frames*fmt.Channels; Samples+=n;
        if((flags&1)!=0) Discontinuities++; if((flags&4)!=0) TimestampErrors++;
        if((flags&2)!=0) { SilentPackets++; return; }
        if(bytes.Length!=checked((int)(frames*fmt.Align))) throw new InvalidOperationException("Packet length mismatch.");
        for(int i=0;i<bytes.Length;i+=fmt.Bytes) {
            double v;
            if(fmt.Float) v=BitConverter.ToSingle(bytes.Slice(i,4));
            else if(fmt.Bits==8) v=(bytes[i]-128)/128.0;
            else if(fmt.Bits==16) v=BitConverter.ToInt16(bytes.Slice(i,2))/32768.0;
            else if(fmt.Bits==24) v=((bytes[i]|bytes[i+1]<<8|((sbyte)bytes[i+2])<<16))/8388608.0;
            else v=BitConverter.ToInt32(bytes.Slice(i,4))/2147483648.0;
            if(!double.IsFinite(v)) { BadSamples++; continue; }
            SumSquares+=v*v; Peak=Math.Max(Peak,Math.Abs(v));
        }
    }
    public double RMS => Samples==0?0:Math.Sqrt(SumSquares/Samples);
}

partial class Program {
    const uint Loopback=0x00020000, EventCallback=0x00040000; const int BufferEmpty=0x08890001;
    static readonly Guid EnumeratorClass=new("BCDE0395-E52F-467C-8E3D-C4579291692E");
    [DllImport("ole32.dll")] static extern int PropVariantClear(ref PropVariant v);
    static void Check(int hr,string operation) {
        if(hr>=0) return;
        string reason=unchecked((uint)hr) switch {
            0x88890004 => "ENDPOINT INVALIDATED - stop; no automatic switch",
            0x88890026 => "STREAM RESOURCES INVALIDATED - stop",
            0x88890010 => "WINDOWS AUDIO SERVICE NOT RUNNING - stop",
            _ => "WASAPI ERROR"
        };
        throw new COMException(reason+": "+operation+" failed (0x"+hr.ToString("X8")+")",hr);
    }
    static void Release(object? x) { if(x!=null && Marshal.IsComObject(x)) Marshal.ReleaseComObject(x); }
    static IDeviceEnumerator Enumerator() => (IDeviceEnumerator)Activator.CreateInstance(Type.GetTypeFromCLSID(EnumeratorClass,true)!)!;
    static string Name(IDevice device) {
        IPropertyStore? s=null;
        try {
            Check(device.OpenPropertyStore(0,out s),"OpenPropertyStore read");
            var key=new PropertyKey{fmtid=new Guid("A45C254E-DF1C-4EFD-8020-67D146A850E0"),pid=14};
            Check(s.GetValue(ref key,out var v),"GetValue");
            try { return v.vt==31?Marshal.PtrToStringUni(v.ptr)??"(unnamed)":"(unnamed)"; }
            finally { PropVariantClear(ref v); }
        } catch(COMException) { return "(name unavailable)"; }
        finally { Release(s); }
    }
    static List<(string Id,string Name)> Endpoints() {
        var result=new List<(string Id,string Name)>();
        var en=Enumerator(); IDeviceCollection? col=null;
        try {
            Check(en.EnumAudioEndpoints(0,1,out col),"Enum active render devices");
            Check(col.GetCount(out uint count),"GetCount");
            for(uint i=0;i<count;i++) {
                Check(col.Item(i,out var d),"Item");
                try { Check(d.GetId(out var id),"GetId"); result.Add((id,Name(d))); }
                finally { Release(d); }
            }
            return result;
        } finally {Release(col);Release(en);}
    }
    static void PrintEndpoints(List<(string Id,string Name)> devices) {
        for(int i=0;i<devices.Count;i++) Console.WriteLine($"[{i+1}] {devices[i].Name}\n  {devices[i].Id}");
    }
    static int List() {
        var devices=Endpoints(); PrintEndpoints(devices);
        if(devices.Count==0) Console.WriteLine("No active render endpoints.");
        return 0;
    }
    static int Interactive() {
        if(Console.IsInputRedirected) { Console.Error.WriteLine("Interactive mode requires a human-controlled console."); return 2; }
        var devices=Endpoints();
        if(devices.Count==0) { Console.Error.WriteLine("No active render endpoints."); return 1; }
        PrintEndpoints(devices);
        Console.Write("Select endpoint number (Enter cancels): ");
        string? selected=Console.ReadLine();
        if(string.IsNullOrWhiteSpace(selected)) return 0;
        if(!int.TryParse(selected,out int index)||index<1||index>devices.Count) { Console.Error.WriteLine("Invalid endpoint number; stopped.");return 2; }
        Console.Write("Duration in seconds (1..3600, Enter cancels): ");
        string? duration=Console.ReadLine();
        if(string.IsNullOrWhiteSpace(duration)) return 0;
        if(!int.TryParse(duration,out int seconds)||seconds<1||seconds>3600) { Console.Error.WriteLine("Invalid duration; stopped.");return 2; }
        var chosen=devices[index-1];
        Console.WriteLine($"Selected: {chosen.Name}; {seconds}s. Play ONLY authorized non-musical test material. All other audio off. Measures levels only; no audio file or transmission.");
        Console.Write("Type MEDIR to authorize capture, anything else cancels: ");
        if(!string.Equals(Console.ReadLine()?.Trim(),"MEDIR",StringComparison.Ordinal)) { Console.WriteLine("Cancelled; no capture.");return 0; }
        return Capture(chosen.Id,seconds);
    }
    static string Db(double x) => x>0?(20*Math.Log10(x)).ToString("F1",System.Globalization.CultureInfo.InvariantCulture):"-inf";
    static double QpcNow100ns() => (double)Stopwatch.GetTimestamp()*10_000_000.0/Stopwatch.Frequency; static ulong? ValidStamp(ulong stamp,uint flags) => stamp!=0 && (flags&4)==0?stamp:null;
    static unsafe int Capture(string id,int seconds) {
        var en=Enumerator(); IDevice? dev=null; IAudioClient? client=null; IAudioCaptureClient? cap=null;
        IntPtr fmtPtr=IntPtr.Zero; bool started=false; int stop=0;
        using var wake=new EventWaitHandle(false,EventResetMode.AutoReset);
        ConsoleCancelEventHandler handler=(_,e)=>{e.Cancel=true;Interlocked.Exchange(ref stop,1);wake.Set();};
        Console.CancelKeyPress+=handler;
        try {
            Check(en.GetDevice(id,out dev),"Get selected endpoint");
            Check(((IEndpoint)dev).GetDataFlow(out int flow),"GetDataFlow");
            if(flow!=0) throw new InvalidOperationException("Selected endpoint is not render; refusing.");
            Check(dev.GetState(out var state),"GetState");
            if((state&1)==0) throw new InvalidOperationException("Endpoint not active; refusing.");
            Guid iid=typeof(IAudioClient).GUID;
            Check(dev.Activate(ref iid,23,IntPtr.Zero,out var obj),"Activate audio client");
            client=(IAudioClient)obj;
            Check(client.GetMixFormat(out fmtPtr),"GetMixFormat");
            var f=Format.Read(fmtPtr);
            Check(client.Initialize(0,Loopback|EventCallback,0,0,fmtPtr,IntPtr.Zero),"Initialize shared loopback");
            Check(client.SetEventHandle(wake.SafeWaitHandle.DangerousGetHandle()),"SetEventHandle");
            iid=typeof(IAudioCaptureClient).GUID;
            Check(client.GetService(ref iid,out obj),"GetService capture");
            cap=(IAudioCaptureClient)obj;
            Console.WriteLine($"CAPTURE selected render endpoint: {Name(dev)}; {f.Rate} Hz {f.Channels} ch {f.Bits} bit. No recording/network. Ctrl+C stops.");
            Check(client.Start(),"Start");started=true;
            var clock=Stopwatch.StartNew();long report=500,lastPacket=-1;ulong? latestQpc=null;long totalFrames=0,totalPackets=0,totalDisc=0,totalErrors=0;
            var meter=new Meter();
            while(clock.ElapsedMilliseconds<seconds*1000L && Volatile.Read(ref stop)==0) {
                wake.WaitOne(50);
                if(Volatile.Read(ref stop)!=0) break;
                Check(cap.GetNextPacketSize(out uint n),"GetNextPacketSize");
                while(n>0 && Volatile.Read(ref stop)==0 && clock.ElapsedMilliseconds<seconds*1000L) {
                    int hr=cap.GetBuffer(out var ptr,out var frames,out var flags,out _,out var stamp);
                    Check(hr,"GetBuffer");
                    if(hr==BufferEmpty) break; if(frames==0) { Check(cap.ReleaseBuffer(0),"ReleaseBuffer empty");break; }
                    try {
                        var bytes=(flags&2)!=0?ReadOnlySpan<byte>.Empty:new ReadOnlySpan<byte>((void*)ptr,checked((int)(frames*f.Align)));
                        meter.Read(bytes,f,frames,flags);
                        lastPacket=clock.ElapsedMilliseconds;latestQpc=ValidStamp(stamp,flags);
                    } finally { Check(cap.ReleaseBuffer(frames),"ReleaseBuffer"); }
                    Check(cap.GetNextPacketSize(out n),"GetNextPacketSize");
                }
                long now=clock.ElapsedMilliseconds;
                if(now>=report) { Check(dev.GetState(out var currentState),"Check endpoint state"); if((currentState&1)==0) throw new InvalidOperationException("ENDPOINT INACTIVE - stop; no automatic switch.");
                    totalFrames+=meter.Frames;totalPackets+=meter.Packets;totalDisc+=meter.Discontinuities;totalErrors+=meter.TimestampErrors;
                    string age=lastPacket<0?"n/a":(now-lastPacket).ToString();
                    string qpcAge=latestQpc.HasValue?((QpcNow100ns()-latestQpc.Value)/10_000).ToString("F1"):"n/a";
                    Console.WriteLine($"t={now/1000.0:F1}s packets={meter.Packets} frames={meter.Frames} rms_dbfs={(meter.Samples>0?Db(meter.RMS):"n/a")} peak_dbfs={(meter.Samples>0?Db(meter.Peak):"n/a")} silent_packets={meter.SilentPackets} disc={meter.Discontinuities} timestamp_errors={meter.TimestampErrors} bad_samples={meter.BadSamples} last_packet_ms={age} qpc_age_ms={qpcAge}");
                    meter=new Meter();report=now+500;
                }
            }
            Console.WriteLine($"STOP packets={totalPackets+meter.Packets} frames={totalFrames+meter.Frames} discontinuities={totalDisc+meter.Discontinuities} timestamp_errors={totalErrors+meter.TimestampErrors}");
            return 0;
        } finally {
            Console.CancelKeyPress-=handler;
            if(started && client!=null) { int hr=client.Stop(); if(hr<0) Console.Error.WriteLine($"Stop HRESULT 0x{hr:X8}"); }
            Release(cap);Release(client);if(fmtPtr!=IntPtr.Zero)Marshal.FreeCoTaskMem(fmtPtr);Release(dev);Release(en);
        }
    }
    static void Assert(bool ok,string label) { if(!ok)throw new Exception("FAIL "+label);Console.WriteLine("PASS "+label); }
    static int SelfTest() {
        var fmt=new Format(2,48000,16,4,false);
        var m=new Meter(); byte[] values={0,64,0,192,0,64,0,192};
        m.Read(values,fmt,2,0);
        Assert(m.Frames==2&&m.Packets==1&&Math.Abs(m.RMS-.5)<1e-8&&Math.Abs(m.Peak-.5)<1e-8,"PCM16 RMS/peak");
        m.Read(ReadOnlySpan<byte>.Empty,fmt,2,2|1|4);
        Assert(m.SilentPackets==1&&m.Discontinuities==1&&m.TimestampErrors==1&&Math.Abs(m.RMS-Math.Sqrt(.125))<1e-8,"silent and flag accounting");
        var fm=new Meter();byte[] fl={0,0,0,63,0,0,0,191};fm.Read(fl,new Format(1,48000,32,4,true),2,0);
        Assert(Math.Abs(fm.RMS-.5)<1e-8,"float32 RMS");
        var p24=new Meter();p24.Read(new byte[]{0,0,64,0,0,192},new Format(1,48000,24,3,false),2,0);
        Assert(Math.Abs(p24.RMS-.5)<1e-8,"PCM24 signed");
        Assert(new Meter().Packets==0&&new Meter().RMS==0,"no packets"); Assert(ValidStamp(0,0)==null && ValidStamp(42,4)==null && ValidStamp(42,0)==42,"QPC zero/error rejected"); try { Check(unchecked((int)0x88890004),"synthetic"); throw new Exception("FAIL invalidation"); } catch(COMException ex) { Assert(ex.Message.Contains("ENDPOINT INVALIDATED"),"invalidated endpoint is an error"); }
        Console.WriteLine("Selftest only: no COM, no audio device, no playback, no files.");
        return 0;
    }
    [MTAThread] static int Main(string[] args) {
        try {
            if(args.Length==1&&args[0]=="selftest") { SelfTest(); return ProcessSelfTest(); } if(args.Length==1&&args[0]=="process-interactive") return ProcessInteractive(); if(args.Length==1&&args[0]=="list-processes") return ListProcesses(); if(args.Length==1&&args[0]=="probe-self-activation") return ProbeSelfActivation();
            if(args.Length==1&&args[0]=="list") return List(); if(args.Length==1&&args[0]=="interactive") return Interactive();
            if(args.Length==4&&args[0]=="capture"&&args[1]=="--authorized"&&!string.IsNullOrWhiteSpace(args[2])&&int.TryParse(args[3],out int seconds)&&seconds>=1&&seconds<=3600) return Capture(args[2],seconds);
            Console.WriteLine("Usage: AudioLab selftest | list | interactive | process-interactive | list-processes | probe-self-activation | capture --authorized \"<explicit render endpoint ID>\" <seconds 1..3600>");
            return args.Length==0?0:2;
        } catch(Exception e) { Console.Error.WriteLine("STOP ERROR: "+e.Message); return 1; }
    }
}



