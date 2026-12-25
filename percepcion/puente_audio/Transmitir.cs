// Percepcion 0.1. Unico archivo nuevo del puente: Program.cs y ProcessLoopback.cs son copias identicas de Audio 0.2.
// Reutiliza su activacion y formato aprobados; en vez de medir niveles, entrega los bloques PCM por stdout al proceso padre.
// Sin red, sin archivos, sin microfono. Si el padre cierra stdin (STOP o caida), la captura termina.
using System.Collections.Concurrent;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text.Json;

static class Puente {
    [MTAThread] static int Main(string[] a) {
        try {
            if(a.Length==1&&a[0]=="aplicaciones") return Program.Aplicaciones();
            if(a.Length==1&&a[0]=="selftest") return Program.PuenteSelfTest();
            if(a.Length==4&&a[0]=="transmitir"&&a[1]=="--autorizado"&&int.TryParse(a[2],out int pid)&&long.TryParse(a[3],out long inicio))
                return Program.Transmitir(pid,inicio);
            Console.Error.WriteLine("Uso: aplicaciones | selftest | transmitir --autorizado PID INICIO");
            return 2;
        } catch(Exception e) { Program.Evento("error",e.Message); return 1; }
    }
}

partial class Program {
    internal const int CabeceraBytes=32;                 // "BSA1",u32 frames,u32 flags,u32 descartados,u64 qpc paquete,u64 qpc ahora (100 ns)
    const int ColaMaxima=400;                            // ~4 s; si el padre se atrasa se descarta lo mas viejo y se informa
    static readonly string[] Llamada={"chatgpt","codex"}; // nunca ofrecer la app que lleva la llamada

    internal static void Evento(string ev,string detalle="") {
        Console.Error.WriteLine(JsonSerializer.Serialize(new Dictionary<string,string>{["ev"]=ev,["detalle"]=detalle}));
    }
    internal static int Aplicaciones() {
        // Selector corto: solo procesos con ventana propia, no los 95 procesos.
        Console.OutputEncoding=new System.Text.UTF8Encoding(false);
        var lista=new List<Dictionary<string,object>>();
        foreach(var (pid,name,start) in EligibleProcesses()) {
            if(Llamada.Contains(name.ToLowerInvariant())) continue;
            try {
                using var p=Process.GetProcessById(pid);
                if(p.MainWindowHandle==IntPtr.Zero||string.IsNullOrWhiteSpace(p.MainWindowTitle)) continue;
                lista.Add(new(){["pid"]=pid,["nombre"]=name,["titulo"]=p.MainWindowTitle,["inicio"]=start.ToString()});
            } catch(ArgumentException){} catch(InvalidOperationException){}
        }
        Console.WriteLine(JsonSerializer.Serialize(lista));
        return 0;
    }
    internal static void Cabecera(Span<byte> h,uint frames,uint flags,uint descartados,ulong qpc,ulong ahora) {
        "BSA1"u8.CopyTo(h);
        BitConverter.TryWriteBytes(h[4..],frames); BitConverter.TryWriteBytes(h[8..],flags);
        BitConverter.TryWriteBytes(h[12..],descartados); BitConverter.TryWriteBytes(h[16..],qpc); BitConverter.TryWriteBytes(h[24..],ahora);
    }
    internal static int PuenteSelfTest() {
        SelfTest(); ProcessSelfTest();
        Span<byte> h=stackalloc byte[CabeceraBytes];
        Cabecera(h,441,2,3,0x1122334455667788,9);
        Assert(h[0]==(byte)'B'&&BitConverter.ToUInt32(h[4..])==441&&BitConverter.ToUInt32(h[12..])==3&&BitConverter.ToUInt64(h[16..])==0x1122334455667788&&BitConverter.ToUInt64(h[24..])==9,"cabecera BSA1");
        Console.WriteLine("Puente selftest PASS: sin activar audio.");
        return 0;
    }
    internal static unsafe int Transmitir(int pid,long inicio) {
        using var target=Process.GetProcessById(pid);
        if(target.HasExited||target.StartTime.ToUniversalTime().Ticks!=inicio) { Evento("fin","la aplicacion elegida ya no es la misma"); return 4; }
        _=target.SafeHandle;
        int stop=0; using var wake=new EventWaitHandle(false,EventResetMode.AutoReset);
        var vigia=new Thread(()=>{ try { var e=Console.OpenStandardInput(); while(e.ReadByte()>=0){} } catch(IOException){} Volatile.Write(ref stop,1); try{wake.Set();}catch(ObjectDisposedException){} }){IsBackground=true};
        vigia.Start();
        var cola=new BlockingCollection<byte[]>(new ConcurrentQueue<byte[]>()); uint descartados=0; bool roto=false;
        var salida=Console.OpenStandardOutput();
        var escritor=new Thread(()=>{ try { foreach(var b in cola.GetConsumingEnumerable()) { salida.Write(b); salida.Flush(); } } catch(IOException){ Volatile.Write(ref roto,true); } }){IsBackground=true};
        escritor.Start();
        IAudioClient? client=null; IAudioCaptureClient? cap=null; IntPtr fmt=IntPtr.Zero; bool started=false;
        try {
            client=ActivateProcess(pid,10000);
            var native=ProcessFormat(); fmt=Marshal.AllocCoTaskMem(Marshal.SizeOf<WavePcm>()); Marshal.StructureToPtr(native,fmt,false);
            var f=Format.Read(fmt);
            Check(client.Initialize(0,Loopback|EventCallback|AutoConvertPcm,0,0,fmt,IntPtr.Zero),"Initialize");
            Check(client.SetEventHandle(wake.SafeWaitHandle.DangerousGetHandle()),"SetEventHandle");
            var iid=typeof(IAudioCaptureClient).GUID; Check(client.GetService(ref iid,out var obj),"GetService"); cap=(IAudioCaptureClient)obj;
            Check(client.Start(),"Start"); started=true; Evento("listo",target.ProcessName);
            while(Volatile.Read(ref stop)==0&&!Volatile.Read(ref roto)) {
                wake.WaitOne(50);
                if(target.HasExited) { Evento("fin","la aplicacion elegida se cerro"); return 4; }
                Check(cap.GetNextPacketSize(out uint n),"GetNextPacketSize");
                while(n>0&&Volatile.Read(ref stop)==0) {
                    int hr=cap.GetBuffer(out var ptr,out var frames,out var flags,out _,out var stamp); Check(hr,"GetBuffer");
                    if(hr==BufferEmpty) break;
                    var b=new byte[CabeceraBytes+checked((int)(frames*f.Align))];
                    try {
                        ulong ahora=(ulong)QpcNow100ns();
                        Cabecera(b,frames,flags,descartados,(flags&4)!=0?ahora:stamp,ahora);
                        if((flags&2)==0) new ReadOnlySpan<byte>((void*)ptr,b.Length-CabeceraBytes).CopyTo(b.AsSpan(CabeceraBytes));
                    } finally { Check(cap.ReleaseBuffer(frames),"ReleaseBuffer"); }
                    if(frames>0) { if(cola.Count>=ColaMaxima&&cola.TryTake(out _)) descartados++; cola.Add(b); }
                    Check(cap.GetNextPacketSize(out n),"GetNextPacketSize");
                }
            }
            return 0;
        } finally {
            cola.CompleteAdding();
            if(started&&client!=null) client.Stop();
            Release(cap); Release(client); if(fmt!=IntPtr.Zero) Marshal.FreeCoTaskMem(fmt);
            escritor.Join(500);
        }
    }
}
