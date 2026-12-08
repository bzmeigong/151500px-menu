using System;
using System.Collections.Generic;
using System.IO;
using System.Net.Http;
using System.Net.WebSockets;
using System.Text;
using System.Threading;
using System.Threading.Tasks;
using System.Web.Script.Serialization;
using Map = System.Collections.Generic.Dictionary<string, object>;

// Each user action has a unique request and a bounded response. Losing a
// connection never retries a mutation. Read-only refreshes use HTTP.
sealed class ControlClient : IDisposable
{
    readonly HttpClient http;
    readonly Uri socketAddress;
    readonly int parentId;
    readonly CancellationTokenSource lifetime = new CancellationTokenSource();
    internal readonly JavaScriptSerializer Json = new JavaScriptSerializer { MaxJsonLength = 8 * 1024 * 1024 };
    public ControlClient(Uri address, int parent)
    {
        parentId = parent;
        socketAddress = new UriBuilder(address) { Scheme = "ws", Path = "/websocket" }.Uri;
        http = new HttpClient(new HttpClientHandler { UseProxy = false, AllowAutoRedirect = false }) {
            BaseAddress = address, MaxResponseContentBufferSize = 8 * 1024 * 1024, Timeout = TimeSpan.FromSeconds(15) };
    }
    public static object Get(Map map, params string[] path)
    {
        object value = map;
        foreach (string field in path) {
            var row = value as Map;
            if (row == null || !row.TryGetValue(field, out value)) return null;
        }
        return value;
    }
    void Verify(Map state)
    {
        if (Convert.ToInt32(Get(state,"service","pid")) != parentId)
            throw new IOException("后台进程已改变，请重新打开管理窗口");
    }
    public async Task<Map> Status()
    {
        var raw = await http.GetStringAsync("api/status").ConfigureAwait(false);
        var value = await Task.Run(() => Json.Deserialize<Map>(raw)).ConfigureAwait(false);
        Verify(value);
        return value;
    }
    async Task<Map> Exchange(ClientWebSocket link, string action, object args, CancellationToken token)
    {
        string id = Guid.NewGuid().ToString("N");
        var data = Encoding.UTF8.GetBytes(Json.Serialize(new { id, action, args }));
        await link.SendAsync(new ArraySegment<byte>(data), WebSocketMessageType.Text, true, token);
        byte[] buffer = new byte[16384];
        for (;;) {
            using (var stream = new MemoryStream()) {
                WebSocketReceiveResult read;
                do {
                    read = await link.ReceiveAsync(new ArraySegment<byte>(buffer), token);
                    if (read.MessageType != WebSocketMessageType.Text || stream.Length + read.Count > Json.MaxJsonLength)
                        throw new IOException("连接中断或响应超限，请核对操作结果");
                    stream.Write(buffer, 0, read.Count);
                } while (!read.EndOfMessage);
                var packet = Json.Deserialize<Map>(Encoding.UTF8.GetString(stream.GetBuffer(), 0, (int)stream.Length));
                if (!Equals(Get(packet,"type"),"response") || !Equals(Get(packet,"id"),id)) continue;
                if (!Equals(Get(packet,"ok"),true)) throw new InvalidOperationException(Convert.ToString(Get(packet,"error")));
                return Get(packet,"data") as Map ?? new Map();
            }
        }
    }
    public async Task<Map> Call(string action, object args = null)
    {
        using (var timeout = CancellationTokenSource.CreateLinkedTokenSource(lifetime.Token))
        using (var link = new ClientWebSocket()) {
            timeout.CancelAfter(TimeSpan.FromSeconds(52));
            await link.ConnectAsync(socketAddress, timeout.Token);
            Verify(await Exchange(link, "status", new {}, timeout.Token));
            return await Exchange(link, action, args ?? new {}, timeout.Token);
        }
    }
    public async Task<Map> Preview(string kind, string path)
    {
        if (new FileInfo(path).Length > 5L * 1024 * 1024) throw new IOException("安装包超限");
        await Status();
        using (var body = new MultipartFormDataContent())
        using (var file = File.OpenRead(path)) {
            body.Add(new StreamContent(file), "file", Path.GetFileName(path));
            using (var response = await http.PostAsync("api/"+kind+"/preview", body, lifetime.Token)) {
                var value = Json.Deserialize<Map>(await response.Content.ReadAsStringAsync());
                if (!Equals(Get(value,"ok"),true)) throw new IOException(Convert.ToString(Get(value,"error")));
                return (Map)Get(value,"data");
            }
        }
    }
    public async Task ExportPackage(string kind, string path)
    {
        await Status();
        var bytes = await http.GetByteArrayAsync("api/"+kind+"/export");
        File.WriteAllBytes(path,bytes);
    }
    public void Dispose() { lifetime.Cancel(); http.Dispose(); lifetime.Dispose(); }
}
