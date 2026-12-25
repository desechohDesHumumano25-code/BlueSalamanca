using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Text;
using System.Threading.Tasks;
using System.Web.Script.Serialization;
using System.Windows.Forms;
using Microsoft.Web.WebView2.Core;
using Microsoft.Web.WebView2.WinForms;
namespace SalamancaBrowserV3 {
 internal sealed class Browser:Form {
  private sealed class Page:TabPage {
   internal readonly Policy Gate=new Policy();
   internal readonly WebView2 View=new WebView2{Dock=DockStyle.Fill};
   internal bool Loaded,Served,Closed,Busy;internal int Number;
   internal ulong Nav;internal string ServedUrl;
   internal Ticket Ticket;internal CoreWebView2DownloadOperation Download;
   internal CoreWebView2 Core{get{return View.CoreWebView2;}}
   internal bool Local{get{return !Closed&&Loaded&&Served&&Core!=null&&Policy.Own(Core.Source)&&Core.Source==ServedUrl;}}
  }
  static readonly Color Forest=Color.FromArgb(16,48,41),Jade=Color.FromArgb(11,107,82),Lime=Color.FromArgb(195,246,128);
  readonly TabControl tabs=new TabControl{Dock=DockStyle.Fill};
  readonly TextBox draft=new TextBox{Dock=DockStyle.Top,Multiline=true,Height=72,MaxLength=400,ScrollBars=ScrollBars.Vertical};
  readonly TextBox log=new TextBox{Dock=DockStyle.Fill,Multiline=true,ReadOnly=true,ScrollBars=ScrollBars.Vertical,Font=new Font("Consolas",10),BackColor=Color.FromArgb(239,248,235)};
  readonly Label status=new Label{Dock=DockStyle.Top,Height=65,ForeColor=Lime,Font=new Font("Segoe UI",11,FontStyle.Bold)};
  Button authorize,observe,write,toggle,down,up,download,home,second,reload,add,close;
  readonly System.Windows.Forms.Timer timer=new System.Windows.Forms.Timer{Interval=250};
  readonly string html,root;CoreWebView2Environment env;Page last;int serial;bool creating;
  Page Current{get{return tabs.SelectedTab as Page;}}
  Button Btn(Control parent,string caption,int width,Action act){
   var b=new Button{Text=caption,Width=width,Height=35,FlatStyle=FlatStyle.Flat,BackColor=Jade,ForeColor=Color.White,Margin=new Padding(3),Cursor=Cursors.Hand};
   b.FlatAppearance.BorderSize=0;parent.Controls.Add(b);b.Click+=delegate{try{act();}catch{Note("Error controlado; no se reintenta.");}};return b;
  }
  Label LabelTitle(string text){return new Label{Dock=DockStyle.Top,Height=25,Text=text,ForeColor=Color.White,Font=new Font("Segoe UI",10,FontStyle.Bold)};}
  Browser(){
   root=Path.GetFullPath(AppDomain.CurrentDomain.BaseDirectory).TrimEnd('\\');
   using(var r=new StreamReader(typeof(Browser).Assembly.GetManifestResourceStream("demo.html"),Encoding.UTF8))html=r.ReadToEnd();
   Text="Salamanca Browser V3 / Laboratorio sin red";ClientSize=new Size(1250,780);MinimumSize=new Size(980,680);StartPosition=FormStartPosition.CenterScreen;BackColor=Forest;Font=new Font("Segoe UI",10);AutoScaleMode=AutoScaleMode.Dpi;
   var toolbar=new FlowLayoutPanel{Dock=DockStyle.Top,Height=49,Padding=new Padding(6),BackColor=Forest};
   home=Btn(toolbar,"Estacion 1",140,()=>Go(Policy.Home));second=Btn(toolbar,"Estacion 2",140,()=>Go(Policy.Second));reload=Btn(toolbar,"Recargar",100,()=>{var p=Current;if(p!=null&&p.Core!=null){Invalidate(p,"Recarga");p.Core.Reload();}});
   add=Btn(toolbar,"+ Pestana",115,async()=>await AddTab());close=Btn(toolbar,"Cerrar pestana",125,CloseCurrent);
   var side=new Panel{Dock=DockStyle.Right,Width=360,Padding=new Padding(12),BackColor=Forest};
   var commands=new FlowLayoutPanel{Dock=DockStyle.Top,Height=176,WrapContents=true};
   authorize=Btn(commands,"Autorizar / revocar",326,GrantOrRevoke);
   observe=Btn(commands,"Observar",156,async()=>await Act(Op.Observe));
   toggle=Btn(commands,"Alternar senal",156,async()=>await Act(Op.Toggle));
   up=Btn(commands,"Scroll arriba",156,async()=>await Act(Op.ScrollUp));down=Btn(commands,"Scroll abajo",156,async()=>await Act(Op.ScrollDown));
   download=Btn(commands,"Descargar reporte local .txt",326,async()=>await Act(Op.Download));
   var inputRow=new FlowLayoutPanel{Dock=DockStyle.Top,Height=45};
   write=Btn(inputRow,"Preparar borrador (no envia)",326,async()=>await Act(Op.Draft));
   side.Controls.Add(log);side.Controls.Add(LabelTitle("RESULTADO / ACTIVIDAD"));side.Controls.Add(inputRow);side.Controls.Add(draft);side.Controls.Add(LabelTitle("BORRADOR SEGURO / 400 CARACTERES"));side.Controls.Add(commands);side.Controls.Add(status);side.Controls.Add(LabelTitle("SALAMANCA / LABORATORIO"));
   Controls.Add(tabs);Controls.Add(side);Controls.Add(toolbar);
   tabs.SelectedIndexChanged+=delegate{
    if(last!=null&&last!=Current&&!last.Closed)Revoke(last,"Cambio de pestana");last=Current;Sync();
   };
   timer.Tick+=delegate{
    foreach(Page p in tabs.TabPages){
     if(p.Gate.Granted&&!p.Gate.Live)Revoke(p,"Permiso vencido");
     if(p.Ticket!=null&&Stopwatch.GetTimestamp()>=p.Ticket.Deadline){
      p.Ticket=null;Note("Pestana "+p.Number+": descarga sin confirmacion a tiempo; no se reintenta.");
      if(p.Download!=null){try{p.Download.Cancel();}catch{}p.Download=null;}
     }
    }Sync();
   };
   Shown+=async delegate{await Init();};FormClosing+=delegate{timer.Stop();foreach(Page p in tabs.TabPages){Revoke(p,"Cerrar");p.Closed=true;}};
   Sync();timer.Start();
  }
  void Note(string s){
   if(IsDisposed||Disposing)return;
   log.AppendText(DateTime.Now.ToString("HH:mm:ss")+" "+s+Environment.NewLine);
   if(log.TextLength>10000)log.Text=log.Text.Substring(log.TextLength-8000);
  }
  void Sync(){
   if(IsDisposed||Disposing)return;var p=Current;
   bool ready=p!=null&&!p.Closed&&p.Core!=null;bool own=ready&&p.Local;
   bool granted=own&&p.Gate.Live;bool idle=ready&&!p.Busy&&p.Ticket==null&&p.Download==null;
   authorize.Enabled=own&&(idle||granted);authorize.Text=granted?"Revocar permiso":"Autorizar documento (5 min)";
   observe.Enabled=toggle.Enabled=write.Enabled=down.Enabled=up.Enabled=download.Enabled=granted&&idle;
   draft.Enabled=granted&&idle;home.Enabled=second.Enabled=reload.Enabled=ready;add.Enabled=env!=null&&!creating;close.Enabled=ready&&tabs.TabCount>1;
   status.ForeColor=granted?Lime:Color.White;
   status.Text=!ready?"Iniciando motor...":!own?"Documento no verificado / BLOQUEADO":granted?"LOCAL AUTORIZADO / "+(idle?"listo":"en curso; puede revocar"):"LOCAL / sin permiso";
  }
  void Revoke(Page p,string reason){
   if(p==null||p.Closed)return;
   p.Gate.Revoke();p.Ticket=null;
   if(p.Download!=null){try{p.Download.Cancel();}catch{}p.Download=null;}
   Note("Pestana "+p.Number+": "+reason+" / revocado.");
  }
  void Invalidate(Page p,string reason){Revoke(p,reason);p.Loaded=false;p.Served=false;p.ServedUrl=null;Sync();}
  void Go(string url){
   var p=Current;if(p==null||p.Core==null||!Policy.Own(url))return;
   Invalidate(p,"Navegacion solicitada");p.Core.Navigate(url);
  }
  void CloseCurrent(){
   var p=Current;if(p==null||tabs.TabCount<2)return;Revoke(p,"Cerrar pestana");p.Closed=true;tabs.TabPages.Remove(p);p.Dispose();last=Current;Sync();
  }
  static bool NoReparse(string path){
   string full=Path.GetFullPath(path);
   while(!String.IsNullOrEmpty(full)){
    if(Directory.Exists(full)&&(File.GetAttributes(full)&FileAttributes.ReparsePoint)!=0)return false;
    if(File.Exists(full)&&(File.GetAttributes(full)&FileAttributes.ReparsePoint)!=0)return false;
    var parent=Path.GetDirectoryName(full.TrimEnd('\\'));if(String.IsNullOrEmpty(parent)||parent==full)break;full=parent;
   }return true;
  }
  async Task Init(){
   try{
    const string authorized=@"D:\SalamancaLabs\SalamancaBrowserV3";
    if(!String.Equals(root,authorized,StringComparison.OrdinalIgnoreCase)||!NoReparse(root))throw new InvalidOperationException("raiz");
    foreach(string name in new[]{"WEBVIEW2_USER_DATA_FOLDER","WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS","WEBVIEW2_BROWSER_EXECUTABLE_FOLDER"})
     if(!String.IsNullOrEmpty(Environment.GetEnvironmentVariable(name)))throw new InvalidOperationException("override");
    string profile=Path.Combine(root,"PerfilV3");
    if(!Policy.SafeFolder(profile,root)||!NoReparse(profile))throw new InvalidOperationException("perfil");
    env=await CoreWebView2Environment.CreateAsync(null,profile);
    if(!String.Equals(Path.GetFullPath(env.UserDataFolder).TrimEnd('\\'),profile,StringComparison.OrdinalIgnoreCase))throw new InvalidOperationException("perfil");
    await AddTab();
   }catch(Exception){Note("No se pudo iniciar WebView2 aislado en D:.");}
  }
  async Task AddTab(){
   if(env==null||creating)return;creating=true;Page p=null;
   try{
    p=new Page{Number=++serial};p.Text="Pestana "+p.Number;
    p.Controls.Add(p.View);tabs.TabPages.Add(p);tabs.SelectedTab=p;
    await p.View.EnsureCoreWebView2Async(env);if(p.Closed||IsDisposed||Disposing)return;
    var c=p.Core;c.Settings.IsPasswordAutosaveEnabled=false;c.Settings.IsGeneralAutofillEnabled=false;c.Settings.AreHostObjectsAllowed=false;c.Settings.IsWebMessageEnabled=false;c.Settings.AreDevToolsEnabled=false;c.Settings.AreDefaultContextMenusEnabled=false;
    c.PermissionRequested+=(s,e)=>{e.SavesInProfile=false;e.State=CoreWebView2PermissionState.Deny;};
    c.NewWindowRequested+=(s,e)=>{e.Handled=true;Revoke(p,"Popup bloqueado");Sync();};
    c.LaunchingExternalUriScheme+=(s,e)=>{e.Cancel=true;Revoke(p,"URI externa bloqueada");Sync();};
    c.FrameNavigationStarting+=(s,e)=>{e.Cancel=true;Revoke(p,"Frame bloqueado");Sync();};
    c.NavigationStarting+=(s,e)=>{
     p.Gate.NewDocument();Invalidate(p,"Inicio de documento");p.Nav=e.NavigationId;
     if(p.Closed||!Policy.Own(e.Uri)){e.Cancel=true;Note("Navegacion fuera de fixture rechazada.");}
    };
    c.SourceChanged+=(s,e)=>{if(!p.Closed){Revoke(p,"Cambio de origen/ruta");if(!Policy.Own(c.Source)||c.Source!=p.ServedUrl)p.Loaded=false;Sync();}};
    c.NavigationCompleted+=(s,e)=>{if(p.Closed||e.NavigationId!=p.Nav)return;p.Loaded=e.IsSuccess&&p.Served&&c.Source==p.ServedUrl&&Policy.Own(c.Source);p.Text="Local "+p.Number;Note(p.Local?"Documento propio listo; permiso requerido.":"Documento no verificado.");Sync();};
    c.ProcessFailed+=(s,e)=>Invalidate(p,"Fallo de proceso");
    c.AddWebResourceRequestedFilter("*",CoreWebView2WebResourceContext.All,CoreWebView2WebResourceRequestSourceKinds.All);
    c.WebResourceRequested+=(s,e)=>Serve(p,e);
    c.DownloadStarting+=(s,e)=>StartDownload(p,e);
    c.Navigate(Policy.Home);
   }catch(Exception){Note("Error al iniciar pestana.");}finally{creating=false;Sync();}
  }
  void Serve(Page p,CoreWebView2WebResourceRequestedEventArgs e){
   var url=e.Request.Uri;
   if(!p.Closed&&Policy.Own(url)&&e.ResourceContext==CoreWebView2WebResourceContext.Document&&!String.IsNullOrEmpty(p.Gate.Document)){
    p.Served=true;p.ServedUrl=url;string body=html.Replace("<head>","<head><meta name=\"sal-lab\" content=\""+p.Gate.Document+"\">").Replace("ESTACION_NUMERO",url==Policy.Home?"1":"2");
    e.Response=env.CreateWebResourceResponse(new MemoryStream(Encoding.UTF8.GetBytes(body)),200,"OK","Content-Type: text/html; charset=utf-8\r\nCache-Control: no-store\r\nContent-Security-Policy: default-src 'none'; style-src 'unsafe-inline'; script-src 'none'; object-src 'none'; frame-src 'none'; form-action 'none'; frame-ancestors 'none'; base-uri 'none'");
   }else if(url==Policy.Asset&&AuthorizedTicket(p,url)){
    e.Response=env.CreateWebResourceResponse(new MemoryStream(Policy.Fixture,false),200,"OK","Content-Type: text/plain; charset=utf-8\r\nContent-Disposition: attachment; filename=\"reporte.txt\"\r\nContent-Length: 29\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff");
   }else{
    e.Response=env.CreateWebResourceResponse(new MemoryStream(new byte[0]),403,"Blocked","Cache-Control: no-store");
   }
  }
  bool AuthorizedTicket(Page p,string uri){
   var t=p.Ticket;return t!=null&&Current==p&&p.Local&&p.Gate.Valid(t.Tab,t.Gen,t.Doc,p.Core.Source,true,true)&&t.Match(p.Gate.Tab,p.Gate.Generation,p.Gate.Document,uri);
  }
  void StartDownload(Page p,CoreWebView2DownloadStartingEventArgs e){
   e.Handled=true;var op=e.DownloadOperation;var ticket=p.Ticket;
   if(!AuthorizedTicket(p,op.Uri)||ticket==null||p.Download!=null||!op.TotalBytesToReceive.HasValue||op.TotalBytesToReceive.Value!=(ulong)Policy.Fixture.Length){e.Cancel=true;Note("Descarga no autorizada o longitud no confirmada rechazada.");return;}
   ticket.Used=true;
   try{
    string folder=Path.Combine(root,"Downloads",Guid.NewGuid().ToString("N"));string dest=Path.Combine(folder,"reporte.txt");
    if(!Policy.SafeFolder(dest,root)||!Policy.SafeRelative(Path.GetFileName(dest))||!NoReparse(folder)||Directory.Exists(folder)||File.Exists(dest))throw new InvalidOperationException("destino");
    Directory.CreateDirectory(folder);
    if(!NoReparse(folder)||File.Exists(dest))throw new InvalidOperationException("destino");
    e.ResultFilePath=dest;p.Download=op;
    op.BytesReceivedChanged+=(s,arg)=>{if(op.BytesReceived>Policy.Fixture.Length){try{op.Cancel();}catch{}Note("Limite del fixture excedido.");}};
    op.StateChanged+=(s,arg)=>{
     if(p.Closed||IsDisposed||Disposing)return;
     if(op.State==CoreWebView2DownloadState.InProgress)return;
     bool valid=p.Download==op&&p.Ticket==ticket&&p.Local&&Current==p&&p.Gate.Valid(ticket.Tab,ticket.Gen,ticket.Doc,p.Core.Source,true,true)&&Stopwatch.GetTimestamp()<ticket.Deadline;
     if(p.Download==op)p.Download=null;if(p.Ticket==ticket)p.Ticket=null;
     try{
      if(op.State==CoreWebView2DownloadState.Completed&&valid&&String.Equals(Path.GetFullPath(op.ResultFilePath),dest,StringComparison.OrdinalIgnoreCase)&&NoReparse(dest)&&new FileInfo(dest).Length==Policy.Fixture.Length&&Policy.Verify(File.ReadAllBytes(dest)))
       Note("Descarga local verificada: 29 bytes, SHA256="+Policy.ExpectedHash+"; "+dest);
      else Note("Descarga cancelada o resultado no verificable. No se abre ni reintenta.");
     }catch{Note("Archivo no verificable; no se abre ni reintenta.");}
     Sync();
    };
    Note("Descarga local fija autorizada; esperando estado final.");
   }catch{e.Cancel=true;p.Download=null;p.Ticket=null;Note("Destino de descarga denegado.");}
   Sync();
  }
  void GrantOrRevoke(){
   var p=Current;if(p==null||!p.Local)return;
   if(p.Gate.Live)Revoke(p,"Permiso manual");
   else if(p.Gate.Grant(p.Core.Source,p.Served,p.Loaded))Note("Permiso humano concedido solo para este documento.");
   Sync();
  }
  async Task Act(Op op){
   var p=Current;if(p==null||p.Closed||p.Busy||p.Ticket!=null||p.Download!=null||!p.Local)return;
   Guid tab=p.Gate.Tab;long gen=p.Gate.Generation;string doc=p.Gate.Document,url=p.Core.Source;
   if(!p.Gate.Valid(tab,gen,doc,url,p.Local,p==Current))return;
   string script=Policy.Script(op,doc,url,draft.Text);
   p.Busy=true;bool dispatched=false;Sync();
   try{
    if(!p.Gate.Valid(tab,gen,doc,p.Core.Source,p.Local,p==Current)){Note("Rechazo predespacho.");return;}
    if(op==Op.Download)p.Ticket=new Ticket(tab,gen,doc,Stopwatch.GetTimestamp()+10*Stopwatch.Frequency);
    dispatched=true;string raw=await p.Core.ExecuteScriptAsync(script);
    if(p.Closed||p.IsDisposed)return;
    if(!p.Gate.Valid(tab,gen,doc,p.Core.Source,p.Local,p==Current)){Note("Resultado descartado tras revocacion; efecto anterior incierto.");return;}
    var ser=new JavaScriptSerializer();string inner=ser.DeserializeObject(raw) as string;
    if(inner==null){Note("Respuesta no verificable.");return;}
    var data=ser.DeserializeObject(inner) as Dictionary<string,object>;
    if(data==null){Note("Respuesta no verificable.");return;}
    if(op==Op.Download){Note("Solicitud a WebView2 despachada; comprobar evento y hash.");return;}
    Note(inner);
   }catch{Note(dispatched?"Despacho incierto; no se reintenta.":"Rechazo predespacho.");}
   finally{p.Busy=false;if(!p.Closed)Sync();}
  }
  [STAThread] static int Main(string[] args){
   if(args.Length==1&&args[0]=="--self-test"){
    using(var output=new StreamWriter(Console.OpenStandardOutput(),new UTF8Encoding(false)){AutoFlush=true})
     try{output.WriteLine("PASS "+Policy.SelfTest()+" policy/broker/script assertions; GUI not initialized");return 0;}catch(Exception e){output.WriteLine(e.Message);return 1;}
   }
   Application.EnableVisualStyles();Application.SetCompatibleTextRenderingDefault(false);using(var f=new Browser())Application.Run(f);return 0;
  }
 }
}

