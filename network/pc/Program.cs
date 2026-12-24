using System.Diagnostics;
using System.Net;
using System.Net.Sockets;

const int port = 32145;
const byte ping = 1;
const byte pong = 2;
const byte discover = 3;
const byte offer = 4;

var discovery = args is ["discover"] or ["discover", _];
var addressText = args is [_, var enteredAddress] ? enteredAddress : "255.255.255.255";
if ((!discovery && args is not [("host" or "probe"), _]) ||
    !IPAddress.TryParse(addressText, out var address) ||
    address.AddressFamily != AddressFamily.InterNetwork ||
    (address.Equals(IPAddress.Any) && args[0] != "host") ||
    (address.GetAddressBytes()[0] >= 224 && !(discovery && address.Equals(IPAddress.Broadcast))))
{
    Console.Error.WriteLine("Usage: LanProbe host|probe <IPv4 address> | discover [broadcast IPv4]");
    return 2;
}

try
{
    var endpoint = new IPEndPoint(address, port);
    if (args[0] == "host")
    {
        using var host = new UdpClient(endpoint);
        Console.WriteLine($"LAN probe listening on {endpoint}. Press Ctrl+C to stop.");
        while (true)
        {
            var request = await host.ReceiveAsync();
            if (IsFrame(request.Buffer, ping))
                request.Buffer[5] = pong;
            else if (IsFrame(request.Buffer, discover))
                request.Buffer[5] = offer;
            else
                continue;

            await host.SendAsync(request.Buffer, request.RemoteEndPoint);
        }
    }

    using var client = new UdpClient(AddressFamily.InterNetwork);
    client.EnableBroadcast = discovery;
    if (!discovery)
        client.Connect(endpoint);
    byte[] requestFrame = [(byte)'L', (byte)'A', (byte)'N', (byte)'P', 1, discovery ? discover : ping, 0, 0, 0, 0, 0, 0];
    Random.Shared.NextBytes(requestFrame.AsSpan(8));
    using var timeout = new CancellationTokenSource(TimeSpan.FromSeconds(2));
    var start = Stopwatch.GetTimestamp();
    if (discovery)
        await client.SendAsync(requestFrame, endpoint, timeout.Token);
    else
        await client.SendAsync(requestFrame, timeout.Token);
    var hosts = new HashSet<IPAddress>();
    while (true)
    {
        if (discovery && timeout.IsCancellationRequested)
            return hosts.Count > 0 ? 0 : ReportTimeout();
        UdpReceiveResult reply;
        try
        {
            reply = await client.ReceiveAsync(timeout.Token);
        }
        catch (OperationCanceledException) when (discovery && hosts.Count > 0)
        {
            return 0;
        }
        catch (SocketException error) when (error.SocketErrorCode == SocketError.ConnectionReset)
        {
            // Windows can report an ICMP port-unreachable response on the UDP socket.
            continue;
        }
        if (reply.RemoteEndPoint.Port != port || !IsFrame(reply.Buffer, discovery ? offer : pong) ||
            !reply.Buffer.AsSpan(8).SequenceEqual(requestFrame.AsSpan(8)))
            continue;

        if (discovery)
        {
            if (hosts.Add(reply.RemoteEndPoint.Address))
                Console.WriteLine($"Host v1: {reply.RemoteEndPoint}");
            continue;
        }
        Console.WriteLine($"Echo v1 from {endpoint}: {Stopwatch.GetElapsedTime(start).TotalMilliseconds:F1} ms");
        return 0;
    }
}
catch (OperationCanceledException)
{
    return ReportTimeout();
}
catch (SocketException error)
{
    Console.Error.WriteLine($"UDP error: {error.Message}");
    return 1;
}

int ReportTimeout()
{
    Console.Error.WriteLine(discovery ? "No hosts found within 2 seconds." : "No matching echo within 2 seconds.");
    return 1;
}

static bool IsFrame(ReadOnlySpan<byte> frame, byte type) =>
    frame.Length == 12 && frame[..4].SequenceEqual("LANP"u8) &&
    frame[4] == 1 && frame[5] == type && frame[6] == 0 && frame[7] == 0;
