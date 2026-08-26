<script lang="ts">
	import { Lock, LockOpen, Check, Eye, EyeOff, LoaderCircle } from '@lucide/svelte';
	import { Popover } from "flowbite-svelte";
	import { onMount } from 'svelte';
	import { slide } from 'svelte/transition';
	import JSEncrypt from 'jsencrypt';
 
	let {
		networks =[],
		publicKey = ""
	} = $props<{
		networks?: Array<{ ssid: string; strength: number; encrypted: boolean }>;
		publicKey?: string;
	}>();

	let baseURL = $state('');
	let connectingSsid = $state<string | null>(null);
	let connectedSsid = $state<string | null>(null);
	let attemptingSsid = $state<string | null>(null); // Tracks the SSID currently being verified
	let password = $state("");
	let showPassword = $state(false);
	let isSubmitting = $state(false);

	function getSignalIcon(strength: number) {
		strength = strength * -1;
		if (strength < 50) return 'Wifi_excellent.png';
		if (strength < 60) return 'Wifi_good.png';
		if (strength < 70) return 'Wifi_fair.png';
		return 'Wifi_weak.png';
	}

	function handleNetworkClick(network: typeof networks) {
		// If clicking the one already open, close it
		if (connectingSsid === network.ssid) {
			connectingSsid = null;
			return;
		}

		console.log("HandleNetworkClick")
		
		connectingSsid = network.ssid;
		password = ""; // Reset password field
		showPassword = false;
	}

	async function submitConnection(ssid: string) {
		// Prevent sending if we need a password but don't have the encryption key yet
		if (password && !publicKey) {
			alert("Security key not loaded yet. Cannot send credentials securely.");
			return;
		}

		isSubmitting = true;
		attemptingSsid = ssid;

		let encryptedPassword = "";
		if (password) {
			const encryptor = new JSEncrypt();
			encryptor.setPublicKey(publicKey);
			
			const result = encryptor.encrypt(password);
			if (!result) {
				alert("Encryption failed!");
				isSubmitting = false;
				attemptingSsid = null;
				return;
			}
			encryptedPassword = result;
		}
		
        try {
            const params = new URLSearchParams();
			params.append("ssid", ssid);
			params.append("password", encryptedPassword);

			const response = await fetch(`${baseURL}/submit_wifi_credentials`, {
				method: "POST",
				body: params
			});

            if (!response.ok) {
                const errorText = await response.text();
                throw new Error(`Server responded with ${response.status}: ${errorText}`);
            }
            
			console.log("Credentials submitted securely, waiting for ESP32 verification...");

        } catch (error) {
            isSubmitting = false;
			attemptingSsid = null;
            if (error instanceof Error) {
                alert(`Error submitting credentials: ${error.message}`);
            } else {
                alert('An unknown error occurred while submitting credentials.');
            }
        }
    }

	onMount(() => {
		baseURL = window.location.origin;
		const source = new EventSource(`${baseURL}/connection_status`);

		source.addEventListener('wifi_status', (e: Event) => {
		const msgEvent = e as MessageEvent;
		
		let status = "";
		let ip = "";

		// Safely check if the incoming data is JSON or plain string
		try {
			const data = JSON.parse(msgEvent.data);
			status = data.status;
			ip = data.ip;
		} catch (err) {
			// Fallback for plain strings like "connecting" or "failed"
			status = msgEvent.data;
		}

		console.log("SSE WiFi Status Update:", status);

		if (status === "connecting") {
			isSubmitting = true;
		} 
		else if (status === "success") {
			isSubmitting = false;
			connectedSsid = attemptingSsid;
			attemptingSsid = null;
			connectingSsid = null; // Close the password dropdown
			
			// Show the user the new IP address
			alert(`Connected Successfully! The ESP will automatically restart. Access under the Address: ${ip}`);
		} 
		else if (status === "failed") {
			isSubmitting = false;
			attemptingSsid = null;
			alert("Connection Failed. Please check the password and try again.");
		}
	});

		// Cleanup listener when component unmounts
		return () => {
			source.close();
		};
	});

</script>

<div class="max-w-md mx-auto mt-10 overflow-hidden bg-white border border-slate-200 shadow-xl rounded-2xl font-sans">
	<!-- Header -->
	<div class="px-6 py-4 bg-slate-50 border-b border-slate-200">
		<h2 class="text-lg font-semibold text-slate-800 tracking-tight">Wi-Fi Networks</h2>
		<p class="text-xs text-slate-500">Select a network to connect</p>
	</div>

	<!-- List -->
	<ul class="divide-y divide-slate-100">
		{#each networks as network (network.ssid)}
			{@const signalIcon = getSignalIcon(network.strength)}
			{@const isActive = connectingSsid === network.ssid}
			{@const isConnected = connectedSsid === network.ssid}

			<li class="transition-colors {isActive ? 'bg-blue-50/50' : ''}">
				<button
					onclick={() => handleNetworkClick(network)}
					disabled={isSubmitting}
					class="w-full flex items-center px-6 py-4 transition-all duration-200 hover:bg-blue-100 group focus:outline-none">
					<div class="flex-shrink-0 mr-4">
						<img src={signalIcon} alt="Signal strength" class="w-5 h-5 object-contain opacity-100 group-hover:opacity-60 transition-opacity"/>
						<Popover class="w-32 text-sm font-light " title="Signal Strength">{network.strength} dBm</Popover>
					</div>
					<div class="flex-grow text-left">
						<span class="block font-medium {isConnected ? 'text-blue-600' : 'text-slate-700'}">
							{network.ssid}
						</span>
						{#if isConnected}
							<span class="text-[10px] uppercase font-bold text-blue-500">Connected</span>
						{/if}
					</div>
					<div class="flex items-center space-x-3 ml-4 text-slate-500">
						{#if network.encrypted}
							<Lock size={16} />
						{:else}
							<LockOpen size={16}/>
						{/if}
						{#if isConnected}
							<Check size={18}/>
						{/if}
					</div>
				</button>
				<!-- Password Input Area -->
				{#if isActive}
					<div transition:slide={{ duration: 400 }} class="px-6 pb-6 pt-0">
						<form onsubmit={(e) => { e.preventDefault(); submitConnection(network.ssid); }} class="space-y-3">
							{#if !network.encrypted}
								<div class="flex space-x-2">
									<button 
										type="submit"
										disabled={isSubmitting}
										class="flex-grow bg-blue-600 text-white text-sm font-semibold py-2 rounded-lg hover:bg-blue-700 disabled:opacity-50 disabled:cursor-not-allowed transition-colors flex items-center justify-center space-x-2">
										{#if isSubmitting}
											<LoaderCircle size={16} class="animate-spin" />
											<span>Connecting...</span>
										{:else}
											<span>Connect</span>
										{/if}
									</button>
									<button 
										type="button"
										onclick={() => connectingSsid = null}
										class="px-4 py-2 text-sm font-medium text-slate-600 hover:bg-slate-200 rounded-lg transition-colors">
										Cancel
									</button>
								</div>
							{:else}
								<div class="relative">
									<input
										type={showPassword ? "text" : "password"}
										bind:value={password}
										placeholder="Enter Password"
										class="w-full px-4 py-2 pr-10 text-sm border rounded-lg border-slate-200 focus:outline-none focus:ring-2 focus:ring-blue-500/20 focus:border-blue-500 transition-all"/>
									<button type="button" onclick={() => showPassword = !showPassword}
										class="absolute right-3 top-1/2 -translate-y-1/2 text-slate-500 hover:text-slate-600">
										{#if showPassword}
											<EyeOff size={16} />
										{:else}
											<Eye size={16} />
										{/if}
									</button>
								</div>
								<div class="flex space-x-2">
									<button 
										type="submit"
										disabled={password.length < 1 || isSubmitting}
										class="flex-grow bg-blue-600 text-white text-sm font-semibold py-2 rounded-lg hover:bg-blue-700 disabled:opacity-50 disabled:cursor-not-allowed transition-colors flex items-center justify-center space-x-2">
										{#if isSubmitting}
											<LoaderCircle size={16} class="animate-spin" />
											<span>Connecting...</span>
										{:else}
											<span>Connect</span>
										{/if}
									</button>
									<button 
										type="button"
										onclick={() => connectingSsid = null}
										class="px-4 py-2 text-sm font-medium text-slate-600 hover:bg-slate-200 rounded-lg transition-colors">
										Cancel
									</button>
								</div>
							{/if}
						</form>
					</div>
				{/if}
			</li>
		{/each}
	</ul>
</div>