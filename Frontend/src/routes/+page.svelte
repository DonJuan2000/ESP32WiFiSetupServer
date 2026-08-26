<script lang="ts">
    import { onMount } from "svelte";
    import WifiPicker from '../components/wifi_picker.svelte';

    type Network = {
        ssid: string;
        strength: number;
        encrypted: boolean;
    };

    let baseURL = $state('');
    let networks = $state<Network[]>([]);
    let isScanning = $state(false);

    let hasNetworks = $derived(networks.length > 0);  
    
    let publicKey = $state(''); 

    async function fetchPublicKey() {
        try {
            const res = await fetch(`${baseURL}/api/pubkey`);
            publicKey = await res.text();
            console.log("RSA Public Key loaded securely.");
        } catch (e) {
            console.error("Failed to fetch public key", e);
        }
    }

    async function triggerScan() {
        isScanning = true;
        try {
            await fetch(`${baseURL}/scan`);
        } catch (e) {
            console.error("Failed to start scan", e);
            isScanning = false; // reset UI if the request fails completely
        }
    }

    onMount(() => {
        baseURL = window.location.origin;

        fetchPublicKey();

        const networks_event_source = new EventSource(`${baseURL}/networks`);
        networks_event_source.onopen = () => {
            console.log("Eventsource connected!");
            setTimeout(() => {
                triggerScan();
            }, 1000); 
        };

        networks_event_source.addEventListener("networks", (event) => {
            // Turn off the loading spinner when data arrives via SSE
            isScanning = false; 
            try {
                const rawData = JSON.parse(event.data);
                const uniqueMap = rawData.reduce((acc: any, net: any) => {
                    const existing = acc[net.SSID];
                    // Save SSID if not seen, or if this one is stronger
                    if (!existing || net.RSSI > existing.RSSI) {
                        acc[net.SSID] = net;
                    }
                    return acc;
                }, {});

                networks = Object.values(uniqueMap).map((net: any) => ({
                    ssid: net.SSID,
                    strength: net.RSSI,
                    encrypted: net.ecnr_type !== 0 
                }));
            } catch (e) {
                console.error("Failed to parse network JSON", e);
            }
        });

        networks_event_source.onerror = (err) => {
            console.error("EventSource failed:", err);
            isScanning = false;
        };

        return () => {
            if (networks_event_source) {
                networks_event_source.close();
            }
        };
    });
</script>

<main class="min-h-screen bg-slate-100 p-8">
    <!-- Show spinner if we are explicitly scanning or if networks haven't loaded yet -->
    {#if !hasNetworks || isScanning}
        <div class="flex flex-col items-center justify-center pt-20 space-y-4">
            <div class="w-12 h-12 border-4 border-slate-300 border-t-blue-600 rounded-full animate-spin"></div>
            <p class="text-slate-500 font-medium animate-pulse">
                Scanning for networks...
            </p>
        </div>
    {:else}
        <div class="max-w-md mx-auto space-y-6">
            <div class="flex justify-between items-center">
                <h2 class="text-xl font-bold text-slate-700">Available Networks</h2>
                <button 
                    onclick={triggerScan} 
                    class="px-4 py-2 bg-white text-blue-600 text-sm font-medium border border-blue-600 rounded-md shadow-sm hover:bg-blue-50 transition-colors">
                    Refresh
                </button>
            </div>
            <WifiPicker {networks} {publicKey} />
        </div>
    {/if}
</main>