#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <zephyr/net/openthread.h>
#include <openthread/instance.h>
#include <openthread/ip6.h>
#include <openthread/thread.h>
#include <openthread/dataset.h>
#include <openthread/message.h>
#include <openthread/udp.h>

#define RX_THREAD_CHANNEL  26
#define RX_THREAD_PAN_ID   0xabcd
#define RX_UDP_PORT        4242
#define RX_BUF_SIZE        128

static otUdpSocket rx_sock;

static void udp_rx_cb(void *aContext, otMessage *aMessage, const otMessageInfo *aMessageInfo)
{
	char buf[RX_BUF_SIZE];
	char src_str[OT_IP6_ADDRESS_STRING_SIZE];
	uint16_t len;
	int read_len;

	ARG_UNUSED(aContext);

	len = otMessageGetLength(aMessage) - otMessageGetOffset(aMessage);
	if (len >= sizeof(buf)) {
		len = sizeof(buf) - 1;
	}

	read_len = otMessageRead(aMessage, otMessageGetOffset(aMessage), buf, len);
	if (read_len < 0) {
		printk("[RX] Falha ao ler mensagem UDP (%d)\n", read_len);
		return;
	}
	buf[read_len] = '\0';

	if (aMessageInfo) {
		otIp6AddressToString(&aMessageInfo->mPeerAddr, src_str, sizeof(src_str));
	} else {
		strcpy(src_str, "desconhecido");
	}

	printk("[RX] De %s (porta %u) | %d bytes: %s\n",
	       src_str,
	       aMessageInfo ? aMessageInfo->mPeerPort : 0,
	       read_len,
	       buf);
}

static void configure_thread_rx(void)
{
	otInstance *ot = openthread_get_default_instance();
	otOperationalDataset dataset;
	otSockAddr bind_addr;
	otError err;

	if (!ot) {
		printk("[RX] Instancia OpenThread nula\n");
		return;
	}

	memset(&dataset, 0, sizeof(dataset));

	dataset.mActiveTimestamp.mSeconds = 1;
	dataset.mComponents.mIsActiveTimestampPresent = true;

	dataset.mChannel = RX_THREAD_CHANNEL;
	dataset.mComponents.mIsChannelPresent = true;

	dataset.mPanId = RX_THREAD_PAN_ID;
	dataset.mComponents.mIsPanIdPresent = true;

	dataset.mMeshLocalPrefix.m8[0] = 0xfd;
	dataset.mMeshLocalPrefix.m8[1] = 0xde;
	dataset.mMeshLocalPrefix.m8[2] = 0xad;
	dataset.mMeshLocalPrefix.m8[3] = 0x00;
	dataset.mMeshLocalPrefix.m8[4] = 0xbe;
	dataset.mMeshLocalPrefix.m8[5] = 0xef;
	dataset.mMeshLocalPrefix.m8[6] = 0x00;
	dataset.mMeshLocalPrefix.m8[7] = 0x00;
	dataset.mComponents.mIsMeshLocalPrefixPresent = true;

	static const uint8_t net_key[16] = {
		0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77,
		0x88, 0x99, 0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0xff
	};
	memcpy(dataset.mNetworkKey.m8, net_key, sizeof(net_key));
	dataset.mComponents.mIsNetworkKeyPresent = true;

	static const char net_name[] = "SMF-Thread";
	size_t name_len = strlen(net_name);
	if (name_len > OT_NETWORK_NAME_MAX_SIZE) {
		name_len = OT_NETWORK_NAME_MAX_SIZE;
	}
	memcpy(dataset.mNetworkName.m8, net_name, name_len);
	dataset.mComponents.mIsNetworkNamePresent = true;

	openthread_mutex_lock();

	err = otDatasetSetActive(ot, &dataset);
	if (err != OT_ERROR_NONE) {
		printk("[RX] Falha otDatasetSetActive: %d\n", (int)err);
	}

	err = otIp6SetEnabled(ot, true);
	if (err != OT_ERROR_NONE) {
		printk("[RX] Falha otIp6SetEnabled: %d\n", (int)err);
	}

	err = otThreadSetEnabled(ot, true);
	if (err != OT_ERROR_NONE) {
		printk("[RX] Falha otThreadSetEnabled: %d\n", (int)err);
	}

	memset(&rx_sock, 0, sizeof(rx_sock));
	err = otUdpOpen(ot, &rx_sock, udp_rx_cb, NULL);
	if (err == OT_ERROR_NONE) {
		memset(&bind_addr, 0, sizeof(bind_addr));
		bind_addr.mPort = RX_UDP_PORT;
		err = otUdpBind(ot, &rx_sock, &bind_addr, OT_NETIF_THREAD);
		if (err != OT_ERROR_NONE) {
			printk("[RX] Falha otUdpBind na porta %u: %d\n", RX_UDP_PORT, (int)err);
		}
	} else {
		printk("[RX] Falha otUdpOpen: %d\n", (int)err);
	}

	openthread_mutex_unlock();
}

int main(void)
{
	otInstance *ot;
	otDeviceRole last_role = OT_DEVICE_ROLE_DISABLED;

	printk("[RX] Iniciando receptor UDP OpenThread (canal %u, PAN 0x%04x, porta %u)\n",
	       RX_THREAD_CHANNEL, RX_THREAD_PAN_ID, RX_UDP_PORT);

	configure_thread_rx();

	ot = openthread_get_default_instance();
	while (1) {
		if (ot) {
			otDeviceRole role;

			openthread_mutex_lock();
			role = otThreadGetDeviceRole(ot);
			openthread_mutex_unlock();

			if (role != last_role) {
				last_role = role;
				printk("[RX] Novo role Thread: %d\n", (int)role);
			}
		}
		k_sleep(K_SECONDS(1));
	}

	return 0;
}