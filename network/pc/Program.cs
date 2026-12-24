using System.Diagnostics;
using System.Net;
using System.Net.Sockets;

const int port = 32145;
const byte ping = 1;
const byte pong = 2;

if (args is not [("host" or "probe"), var addressText] ||
    !IPAddress.TryParse(addressText, out var address) ||
    address.AddressFamily != AddressFamily.InterNetwork ||
    address.Equals(IPAddress.Any) || address.Equals(IPAddress.Broadcast) ||
    address.GetAddressBytes()[0] >= 224)
{
    Console.Error.WriteLine("Usage: LanProbe host|probe <IPv4 address>");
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
            if (!IsFrame(request.Buffer, ping))
                continue;

            request.Buffer[5] = pong;
            await host.SendAsync(request.Buffer, request.RemoteEndPoint);
        }
    }

    using var client = new UdpClient(AddressFamily.InterNetwork);
    client.Connect(endpoint);
    byte[] requestFrame = [(byte)'L', (byte)'A', (byte)'N', (byte)'P', 1, ping, 0, 0, 0, 0, 0, 0];
    Random.Shared.NextBytes(requestFrame.AsSpan(8));
    using var timeout = new CancellationTokenSource(TimeSpan.FromSeconds(2));
    var start = Stopwatch.GetTimestamp();
    await client.SendAsync(requestFrame, timeout.Token);
    while (true)
    {
        var reply = await client.ReceiveAsync(timeout.Token);
        if (!IsFrame(reply.Buffer, pong) || !reply.Buffer.AsSpan(8).SequenceEqual(requestFrame.AsSpan(8)))
            continue;

        Console.WriteLine($"Echo v1 from {endpoint}: {Stopwatch.GetElapsedTime(start).TotalMilliseconds:F1} ms");
        return 0;
    }
}
catch (OperationCanceledException)
{
    Console.Error.WriteLine("No matching echo within 2 seconds.");
    return 1;
}
catch (SocketException error)
{
    Console.Error.WriteLine($"UDP error: {error.Message}");
    return 1;
}

static bool IsFrame(ReadOnlySpan<byte> frame, byte type) =>
    frame.Length == 12 && frame[..4].SequenceEqual("LANP"u8) &&
    frame[4] == 1 && frame[5] == type && frame[6] == 0 && frame[7] == 0;
