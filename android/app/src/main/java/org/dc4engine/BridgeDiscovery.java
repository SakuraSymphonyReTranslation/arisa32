package org.dc4engine;

import java.io.IOException;
import java.net.DatagramPacket;
import java.net.DatagramSocket;
import java.net.Inet4Address;
import java.net.InetAddress;
import java.net.InterfaceAddress;
import java.net.NetworkInterface;
import java.net.SocketTimeoutException;
import java.nio.charset.StandardCharsets;
import java.security.GeneralSecurityException;
import java.security.SecureRandom;
import java.util.Arrays;
import java.util.Collections;
import java.util.HashSet;
import java.util.Set;
import java.util.concurrent.TimeUnit;

final class BridgeDiscovery {
    private static final int PORT = 32432;
    private static final int SIZE = 116;
    private static final int HEADER = 32;

    private static Set<InetAddress> broadcasts() throws IOException {
        Set<InetAddress> addresses = new HashSet<>();
        for (NetworkInterface nic : Collections.list(NetworkInterface.getNetworkInterfaces())) {
            if (!nic.isUp() || nic.isLoopback() || nic.isPointToPoint()) continue;
            for (InterfaceAddress addr : nic.getInterfaceAddresses()) {
                if (addr.getAddress().isSiteLocalAddress() && addr.getBroadcast() instanceof Inet4Address)
                    addresses.add(addr.getBroadcast());
            }
        }
        if (addresses.isEmpty()) addresses.add(InetAddress.getByName("255.255.255.255"));
        return addresses;
    }

    static BridgeCode find(String digits) throws IOException, GeneralSecurityException {
        byte[] request = new byte[SIZE];
        byte[] signature = BridgeCode.DISCOVERY.getBytes(StandardCharsets.US_ASCII);
        new SecureRandom().nextBytes(request);
        System.arraycopy(signature, 0, request, 0, signature.length);
        Set<InetAddress> targets = broadcasts();
        Set<String> checked = new HashSet<>();
        try (DatagramSocket socket = new DatagramSocket()) {
            socket.setBroadcast(true);
            socket.setSoTimeout(350);
            long end = System.nanoTime() + TimeUnit.SECONDS.toNanos(6);
            long next = 0;
            byte[] data = new byte[SIZE + 1];
            while (!Thread.currentThread().isInterrupted() && System.nanoTime() < end && checked.size() < 8) {
                if (next == 0 || System.nanoTime() >= next) {
                    for (InetAddress target : targets) {
                        try { socket.send(new DatagramPacket(request, SIZE, target, PORT)); }
                        catch (IOException ignored) { }
                    }
                    next = System.nanoTime() + TimeUnit.SECONDS.toNanos(1);
                }
                DatagramPacket reply = new DatagramPacket(data, data.length);
                try { socket.receive(reply); }
                catch (SocketTimeoutException ignored) { continue; }
                if (reply.getPort() != PORT || reply.getLength() != SIZE || !reply.getAddress().isSiteLocalAddress()) continue;
                if (!Arrays.equals(Arrays.copyOf(data, HEADER), Arrays.copyOf(request, HEADER))) continue;
                String peer = reply.getAddress().getHostAddress();
                if (!checked.add(peer)) continue;
                try { return BridgeCode.manual(digits, Arrays.copyOfRange(data, HEADER, SIZE), peer); }
                catch (GeneralSecurityException | IllegalArgumentException ignored) { }
            }
        }
        if (!checked.isEmpty()) throw new GeneralSecurityException();
        throw new IOException();
    }
}
