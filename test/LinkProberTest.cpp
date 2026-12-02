/*
 *  Copyright 2021 (c) Microsoft Corporation.
 *
 *  Licensed under the Apache License, Version 2.0 (the "License");
 *  you may not use this file except in compliance with the License.
 *  You may obtain a copy of the License at
 *
 *  http://www.apache.org/licenses/LICENSE-2.0
 *
 *  Unless required by applicable law or agreed to in writing, software
 *  distributed under the License is distributed on an "AS IS" BASIS,
 *  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *  See the License for the specific language governing permissions and
 *  limitations under the License.
 */

/*
 * LinkProberTest.cpp
 *
 *  Created on: May 12, 2021
 *      Author: taahme
 */

#include <cstdlib>
#include <sys/resource.h>

#include <boost/lexical_cast.hpp>
#include <boost/uuid/uuid_io.hpp>
#include <netinet/ip6.h>
#include <netinet/icmp6.h>

#include "common/MuxException.h"
#include "link_prober/IcmpPayload.h"
#include "LinkProberTest.h"

namespace test
{

LinkProberTest::LinkProberTest() :
    mDbInterfacePtr(std::make_shared<FakeDbInterface> (&mIoService)),
    mFakeMuxPort(
        mDbInterfacePtr,
        mMuxConfig,
        mPortName,
        mServerId,
        mIoService
    ),
    mLinkProber(const_cast<common::MuxPortConfig&> (
        mFakeMuxPort.getMuxPortConfig()),
        mIoService,
        mFakeMuxPort.getLinkProberStateMachinePtr()
    )
{
    mMuxConfig.setTimeoutIpv4_msec(1);
}

size_t LinkProberTest::appendTlvCommand(link_prober::Command commandType)
{
    return mLinkProber.appendTlvCommand(commandType);
}

size_t LinkProberTest::appendTlvSentinel()
{
    return mLinkProber.appendTlvSentinel();
}

size_t LinkProberTest::appendTlvDummy(size_t paddingSize, int seqNo)
{
    return mLinkProber.appendTlvDummy(paddingSize, seqNo);
}

size_t LinkProberTest::findNextTlv(size_t readOffset, size_t bytesTransferred)
{
    return mLinkProber.findNextTlv(readOffset, bytesTransferred);
}

TEST_F(LinkProberTest, InitializeSendBuffer)
{
    // The expected packet checksum uses the first glibc rand() value. Other
    // suites also create probe packets, so establish that fixture explicitly.
    std::srand(1);
    initializeSendBuffer();
    std::array<uint8_t, MUX_MAX_ICMP_BUFFER_SIZE> txBuffer = getTxBuffer();

    ether_header *ethHeader = reinterpret_cast<ether_header *> (txBuffer.data());
    EXPECT_TRUE(memcmp(
        ethHeader->ether_dhost,
        mFakeMuxPort.getMuxPortConfig().getBladeMacAddress().data(),
        sizeof(ethHeader->ether_dhost)
    ) == 0);
    EXPECT_TRUE(ethHeader->ether_type == htons(ETHERTYPE_IP));

    iphdr *ipHeader = reinterpret_cast<iphdr *> (txBuffer.data() + sizeof(ether_header));
    icmphdr *icmpHeader = reinterpret_cast<icmphdr *> (txBuffer.data() + sizeof(ether_header) + sizeof(iphdr));
    link_prober::IcmpPayload *icmpPayload = reinterpret_cast<link_prober::IcmpPayload *> (txBuffer.data() + sizeof(ether_header) + sizeof(iphdr) + sizeof(icmphdr));
    link_prober::Tlv *tlvPtr = reinterpret_cast<link_prober::Tlv *> (txBuffer.data() + sizeof(ether_header) + sizeof(iphdr) + sizeof(icmphdr) + sizeof(*icmpPayload));

    EXPECT_TRUE(ipHeader->ihl == sizeof(iphdr) >> 2);
    EXPECT_TRUE(ipHeader->version == IPVERSION);
    EXPECT_TRUE(ipHeader->tos == 0xb8);
    EXPECT_TRUE(ipHeader->tot_len == htons(sizeof(iphdr) + sizeof(icmphdr) + sizeof(link_prober::IcmpPayload) + sizeof(link_prober::TlvHead)));
    EXPECT_TRUE(ipHeader->frag_off == 0);
    EXPECT_TRUE(ipHeader->ttl == 64);
    EXPECT_TRUE(ipHeader->protocol == IPPROTO_ICMP);
    EXPECT_TRUE(ipHeader->check == 62919);
    EXPECT_TRUE(ipHeader->saddr == htonl(mFakeMuxPort.getMuxPortConfig().getLoopbackIpv4Address().to_v4().to_uint()));
    EXPECT_TRUE(ipHeader->daddr == htonl(mFakeMuxPort.getMuxPortConfig().getBladeIpv4Address().to_v4().to_uint()));

    EXPECT_TRUE(icmpHeader->type == ICMP_ECHO);
    EXPECT_TRUE(icmpHeader->code == 0);
    EXPECT_TRUE(icmpHeader->un.echo.id == htons(mFakeMuxPort.getMuxPortConfig().getServerId()));
    EXPECT_TRUE(icmpHeader->un.echo.sequence == htons(0xffff));

    EXPECT_TRUE(icmpPayload->cookie == htonl(link_prober::IcmpPayload::getSoftwareCookie()));
    EXPECT_TRUE(icmpPayload->version == htonl(link_prober::IcmpPayload::getVersion()));
    EXPECT_TRUE(memcmp(
        icmpPayload->uuid,
        (mLinkProber.mSelfUUID.data+8),
        sizeof(icmpPayload->uuid)
    ) == 0);

    EXPECT_TRUE(tlvPtr->tlvhead.type == link_prober::TlvType::TLV_SENTINEL);
    EXPECT_TRUE(tlvPtr->tlvhead.length == 0);
}

TEST_F(LinkProberTest, InitializeSendBufferIpv6)
{
    boost::asio::ip::address loopbackIpv6Address = boost::asio::ip::make_address("fc02:1000::1");
    boost::asio::ip::address loopback3Ipv6Address = boost::asio::ip::make_address("fc02:1002::1");
    boost::asio::ip::address bladeIpv6Address = boost::asio::ip::make_address("fc02:1001::2");
    mMuxConfig.setLoopbackIpv6Address(loopbackIpv6Address);
    mMuxConfig.setLoopback3Ipv6Address(loopback3Ipv6Address);
    mFakeMuxPort.setServerIpv4Address(bladeIpv6Address);

    initializeSendBuffer();
    std::array<uint8_t, MUX_MAX_ICMP_BUFFER_SIZE> txBuffer = getTxBuffer();

    ether_header *ethHeader = reinterpret_cast<ether_header *> (txBuffer.data());
    EXPECT_TRUE(ethHeader->ether_type == htons(ETHERTYPE_IPV6));

    ip6_hdr *ip6Header = reinterpret_cast<ip6_hdr *> (txBuffer.data() + sizeof(ether_header));
    icmphdr *icmpHeader = reinterpret_cast<icmphdr *> (txBuffer.data() + sizeof(ether_header) + sizeof(ip6_hdr));
    link_prober::IcmpPayload *icmpPayload = reinterpret_cast<link_prober::IcmpPayload *> (txBuffer.data() + sizeof(ether_header) + sizeof(ip6_hdr) + sizeof(icmphdr));
    link_prober::Tlv *tlvPtr = reinterpret_cast<link_prober::Tlv *> (txBuffer.data() + sizeof(ether_header) + sizeof(ip6_hdr) + sizeof(icmphdr) + sizeof(*icmpPayload));

    EXPECT_TRUE((ntohl(ip6Header->ip6_flow) >> 28) == 6);
    EXPECT_TRUE(ip6Header->ip6_plen == htons(sizeof(icmphdr) + sizeof(link_prober::IcmpPayload) + sizeof(link_prober::TlvHead)));
    EXPECT_TRUE(ip6Header->ip6_nxt == IPPROTO_ICMPV6);
    EXPECT_TRUE(ip6Header->ip6_hlim == 64);

    boost::asio::ip::address_v6::bytes_type sourceBytes;
    boost::asio::ip::address_v6::bytes_type destinationBytes;
    memcpy(sourceBytes.data(), &ip6Header->ip6_src, sourceBytes.size());
    memcpy(destinationBytes.data(), &ip6Header->ip6_dst, destinationBytes.size());
    EXPECT_TRUE(boost::asio::ip::address_v6(sourceBytes) == loopbackIpv6Address.to_v6());
    EXPECT_TRUE(boost::asio::ip::address_v6(destinationBytes) == bladeIpv6Address.to_v6());

    EXPECT_TRUE(icmpHeader->type == ICMP6_ECHO_REQUEST);
    EXPECT_TRUE(icmpHeader->code == 0);
    EXPECT_TRUE(icmpHeader->un.echo.id == htons(mFakeMuxPort.getMuxPortConfig().getServerId()));
    EXPECT_TRUE(icmpHeader->un.echo.sequence == htons(0xffff));

    EXPECT_TRUE(icmpPayload->cookie == htonl(link_prober::IcmpPayload::getSoftwareCookie()));
    EXPECT_TRUE(icmpPayload->version == htonl(link_prober::IcmpPayload::getVersion()));
    EXPECT_TRUE(tlvPtr->tlvhead.type == link_prober::TlvType::TLV_SENTINEL);
    EXPECT_TRUE(tlvPtr->tlvhead.length == 0);

    const uint8_t *ipv6 = getTxBufferData() + sizeof(ether_header);
    const uint8_t *icmp = ipv6 + sizeof(ip6_hdr);
    const size_t initialSize = getTxPacketSize();
    auto verifyChecksum = [&](const char *stage) {
        SCOPED_TRACE(stage);
        const size_t payloadLength = (ipv6[4] << 8) | ipv6[5];
        ASSERT_EQ(sizeof(ether_header) + sizeof(ip6_hdr) + payloadLength, getTxPacketSize());

        auto sumWords = [](const uint8_t *bytes, size_t length) {
            uint32_t sum = 0;
            for (size_t index = 0; index < length; ++index) {
                sum += static_cast<uint32_t>(bytes[index]) << (index % 2 == 0 ? 8 : 0);
            }
            return sum;
        };
        uint32_t sum = sumWords(ipv6 + 8, 32) + payloadLength + IPPROTO_ICMPV6
            + sumWords(icmp, payloadLength);
        while (sum >> 16) {
            sum = (sum & 0xffff) + (sum >> 16);
        }
        EXPECT_EQ(sum, 0xffffu);
    };

    verifyChecksum("initial packet");
    handleUpdateSequenceNumber();
    EXPECT_EQ(icmp[6] | icmp[7], 0);
    verifyChecksum("sequence rollover");

    initTxBufferTlvSendSwitch();
    EXPECT_EQ(getTxPacketSize(), initialSize + sizeof(link_prober::TlvHead) + sizeof(link_prober::Command));
    EXPECT_EQ(getTxBufferData()[initialSize - sizeof(link_prober::TlvHead)], link_prober::TlvType::TLV_COMMAND);
    verifyChecksum("command TLV inserted");

    initTxBufferSentinel();
    EXPECT_EQ(getTxPacketSize(), initialSize);
    EXPECT_EQ(getTxBufferData()[initialSize - sizeof(link_prober::TlvHead)], link_prober::TlvType::TLV_SENTINEL);
    verifyChecksum("command TLV removed");
}

TEST_F(LinkProberTest, CalculateChecksum)
{
    link_prober::IcmpPayload *icmpPayload = new (
        getTxBuffer().data() + sizeof(ether_header) + sizeof(iphdr) + sizeof(icmphdr)
    ) link_prober::IcmpPayload();
    boost::uuids::uuid guid = boost::lexical_cast<boost::uuids::uuid> ("44f49d86-c312-414b-b6a1-be82901ac459");
    memcpy((mLinkProber.mSelfUUID.data + 8) , guid.data, (sizeof(mLinkProber.mSelfUUID.data)-8));
    initializeSendBuffer();
    icmphdr *icmpHeader = reinterpret_cast<icmphdr *> (getTxBuffer().data() + sizeof(ether_header) + sizeof(iphdr));
    EXPECT_EQ(icmpHeader->checksum, 22109);
}

TEST_F(LinkProberTest, handleSendSwitchCommand)
{
    boost::uuids::uuid guid = boost::lexical_cast<boost::uuids::uuid> ("44f49d86-c312-414b-b6a1-be82901ac459");
    memcpy((mLinkProber.mSelfUUID.data + 8) , guid.data, (sizeof(mLinkProber.mSelfUUID.data)-8));
    initializeSendBuffer();

    iphdr *ipHeader = reinterpret_cast<iphdr *>(getTxBufferData() + sizeof(ether_header));
    icmphdr *icmpHeader = reinterpret_cast<icmphdr *>(getTxBufferData() + sizeof(ether_header) + sizeof(iphdr));
    ipHeader->id = static_cast<uint16_t> (17767);
    initTxBufferSentinel();
    EXPECT_TRUE(ipHeader->check == 62919);
    EXPECT_EQ(icmpHeader->checksum, 22109);

    initTxBufferTlvSendSwitch();
    EXPECT_TRUE(ipHeader->check == 61895);
    EXPECT_EQ(icmpHeader->checksum, 21847);

    initTxBufferSentinel();
    EXPECT_TRUE(ipHeader->check == 62919);
    EXPECT_EQ(icmpHeader->checksum, 22109);
}

TEST_F(LinkProberTest, handleSendProbeCommand)
{
    boost::uuids::uuid guid = boost::lexical_cast<boost::uuids::uuid> ("44f49d86-c312-414b-b6a1-be82901ac459");
    memcpy((mLinkProber.mSelfUUID.data + 8) , guid.data, (sizeof(mLinkProber.mSelfUUID.data)-8));
    initializeSendBuffer();

    iphdr *ipHeader = reinterpret_cast<iphdr *>(getTxBufferData() + sizeof(ether_header));
    icmphdr *icmpHeader = reinterpret_cast<icmphdr *>(getTxBufferData() + sizeof(ether_header) + sizeof(iphdr));
    ipHeader->id = static_cast<uint16_t> (17767);
    initTxBufferSentinel();
    EXPECT_TRUE(ipHeader->check == 62919);
    EXPECT_EQ(icmpHeader->checksum, 22109);

    initTxBufferTlvSendProbe();
    EXPECT_TRUE(ipHeader->check == 61895);
    EXPECT_EQ(icmpHeader->checksum, 21591);

    initTxBufferSentinel();
    EXPECT_TRUE(ipHeader->check == 62919);
    EXPECT_EQ(icmpHeader->checksum, 22109);
}

TEST_F(LinkProberTest, UpdateEthernetFrame)
{
    link_prober::IcmpPayload *icmpPayload = new (
        getTxBuffer().data() + sizeof(ether_header) + sizeof(iphdr) + sizeof(icmphdr)
    ) link_prober::IcmpPayload();
    boost::uuids::uuid guid = boost::lexical_cast<boost::uuids::uuid> ("44f49d86-c312-414b-b6a1-be82901ac459");
    memcpy((mLinkProber.mSelfUUID.data + 8) , guid.data, (sizeof(mLinkProber.mSelfUUID.data)-8));
    handleUpdateEthernetFrame();

    icmphdr *icmpHeader = reinterpret_cast<icmphdr *> (getTxBuffer().data() + sizeof(ether_header) + sizeof(iphdr));
    EXPECT_EQ(icmpHeader->checksum, 22109);
}

TEST_F(LinkProberTest, UpdateSequenceNo)
{
    link_prober::IcmpPayload *icmpPayload = new (
        getTxBuffer().data() + sizeof(ether_header) + sizeof(iphdr) + sizeof(icmphdr)
    ) link_prober::IcmpPayload();
    boost::uuids::uuid guid = boost::lexical_cast<boost::uuids::uuid> ("44f49d86-c312-414b-b6a1-be82901ac459");
    memcpy((mLinkProber.mSelfUUID.data + 8) , guid.data, (sizeof(mLinkProber.mSelfUUID.data)-8));

    handleUpdateEthernetFrame();

    // update sequence number twice as we start with 0xffff
    handleUpdateSequenceNumber();
    handleUpdateSequenceNumber();

    icmphdr *icmpHeader = reinterpret_cast<icmphdr *> (getTxBuffer().data() + sizeof(ether_header) + sizeof(iphdr));
    EXPECT_EQ(icmpHeader->checksum, 21853);

    EXPECT_TRUE(getRxSelfSeqNo() + 1 == ntohs(icmpHeader->un.echo.sequence));
    EXPECT_TRUE(getRxPeerSeqNo() + 1 == ntohs(icmpHeader->un.echo.sequence));

    // sequence number should still be updated when heartbeat is suspended
    EXPECT_EQ(getRxSelfSeqNo(), 0);
    EXPECT_EQ(getRxPeerSeqNo(), 0);

    handleSuspendTxProbes();
    EXPECT_TRUE(getSuspendTx());
    
    handleSendHeartbeat();
    EXPECT_EQ(getRxSelfSeqNo(), 1);
    EXPECT_EQ(getRxPeerSeqNo(), 1);
}

TEST_F(LinkProberTest, GenerateGuid)
{
    initializeSendBuffer();

    std::array<uint8_t, MUX_MAX_ICMP_BUFFER_SIZE> txBuffer = getTxBuffer();
    link_prober::IcmpPayload *icmpPayload = new (
        txBuffer.data() + sizeof(ether_header) + sizeof(iphdr) + sizeof(icmphdr)
    ) link_prober::IcmpPayload();
    EXPECT_TRUE(memcmp(
        icmpPayload->uuid,
        (mLinkProber.mSelfUUID.data+8),
        sizeof(icmpPayload->uuid)
    ) == 0);
}

TEST_F(LinkProberTest, GenerateGuidAddressFamilies)
{
    auto loopback2Address = boost::asio::ip::make_address("fc00:2::1");
    mMuxConfig.setLoopbackIpv6Address(loopback2Address);
    auto generateGuid = [this](const std::string &loopback, const std::string &soc) {
        auto loopbackAddress = boost::asio::ip::make_address(loopback);
        auto socAddress = boost::asio::ip::make_address(soc);
        if (loopbackAddress.is_v6()) {
            mMuxConfig.setLoopback3Ipv6Address(loopbackAddress);
        } else {
            mMuxConfig.setLoopback3Ipv4Address(loopbackAddress);
        }
        mFakeMuxPort.setServerIpv4Address(socAddress);
        link_prober::LinkProberSw prober(
            const_cast<common::MuxPortConfig&>(mFakeMuxPort.getMuxPortConfig()),
            mIoService,
            mFakeMuxPort.getLinkProberStateMachinePtr()
        );
        return prober.mSelfUUID;
    };

    const auto upperGuid = generateGuid("fc00:1:0:38::", "fc02:1000::3");
    const auto lowerGuid = generateGuid("fc00:1:0:39::", "fc02:1000::3");
    EXPECT_NE(upperGuid, lowerGuid);
    EXPECT_EQ(upperGuid, generateGuid("fc00:1:0:38::", "fc02:1000::3"));
    EXPECT_NE(upperGuid, generateGuid("fc00:1:0:38::", "fc02:1001::3"));
    EXPECT_NE(upperGuid, generateGuid("fc01:1:0:38::", "fc02:1000::3"));

    const auto ipv4Guid = generateGuid("10.1.0.38", "192.168.0.3");
    const auto expectedIpv4Guid = boost::lexical_cast<boost::uuids::uuid>(
        "00000000-0000-0000-0000-000000260003"
    );
    EXPECT_EQ(expectedIpv4Guid, ipv4Guid);
}

TEST_F(LinkProberTest, SuspendTimeoutUsesSelectedAddressFamily)
{
    mMuxConfig.setTimeoutIpv4_msec(100);
    mMuxConfig.setTimeoutIpv6_msec(1000);
    mMuxConfig.setNegativeStateChangeRetryCount(3);
    const auto &config = mFakeMuxPort.getMuxPortConfig();
    mFakeMuxPort.setServerIpv4Address(boost::asio::ip::make_address("192.168.0.3"));
    EXPECT_EQ(400u, config.getLinkWaitTimeout_msec());
    mFakeMuxPort.setServerIpv4Address(boost::asio::ip::make_address("fc02:1000::3"));
    EXPECT_EQ(4000u, config.getLinkWaitTimeout_msec());
    mMuxConfig.setTimeoutIpv4_msec(200);
    EXPECT_EQ(4000u, config.getLinkWaitTimeout_msec());
    mMuxConfig.setTimeoutIpv6_msec(1500);
    EXPECT_EQ(6000u, config.getLinkWaitTimeout_msec());
}

TEST_F(LinkProberTest, UpdateToRMac)
{
    std::array<uint8_t, ETHER_ADDR_LEN> torMac = {0, 'b', 2, 'd', 4, 'f'};
    mMuxConfig.setTorMacAddress(torMac);

    mMuxConfig.setIfUseTorMacAsSrcMac(true);

    boost::asio::ip::address ipAddress = boost::asio::ip::address::from_string("192.168.1.100");
    mFakeMuxPort.setServerIpv4Address(ipAddress);

    initializeSendBuffer();

    std::array<uint8_t, MUX_MAX_ICMP_BUFFER_SIZE> txBuffer = getTxBuffer();
    ether_header *ethHeader = reinterpret_cast<ether_header *> (txBuffer.data());

    EXPECT_TRUE(ethHeader->ether_shost[0] == torMac[0]);
    EXPECT_TRUE(ethHeader->ether_shost[1] == torMac[1]);
    EXPECT_TRUE(ethHeader->ether_shost[2] == torMac[2]);
    EXPECT_TRUE(ethHeader->ether_shost[3] == torMac[3]);
    EXPECT_TRUE(ethHeader->ether_shost[4] == torMac[4]);
    EXPECT_TRUE(ethHeader->ether_shost[5] == torMac[5]);

    iphdr *ipHeader = reinterpret_cast<iphdr *> (txBuffer.data() + sizeof(ether_header));

    EXPECT_TRUE(ipHeader->daddr == htonl(ipAddress.to_v4().to_uint()));
}

TEST_F(LinkProberTest, ReadWriteTlv)
{
    initializeSendBuffer();
    size_t tlvStartOffset = sizeof(ether_header) + sizeof(iphdr) + sizeof(icmphdr) + sizeof(link_prober::IcmpPayload);
    // check initial tx buffer packet size
    EXPECT_TRUE(getTxPacketSize() == tlvStartOffset + sizeof(link_prober::TlvHead));

    // build txBuffer
    resetTxBufferTlv();
    size_t tlvCommandSize = appendTlvCommand(link_prober::Command::COMMAND_SWITCH_ACTIVE);
    EXPECT_TRUE(tlvCommandSize == (sizeof(link_prober::TlvHead) + sizeof(link_prober::Command)));
    size_t tlvSentinelSize = appendTlvSentinel();
    EXPECT_TRUE(tlvSentinelSize == sizeof(link_prober::TlvHead));
    EXPECT_TRUE(getTxPacketSize() == tlvStartOffset + tlvCommandSize + tlvSentinelSize);

    // build rxBuffer
    size_t bytesTransferred = getTxPacketSize();
    memcpy(getRxBufferData(), getTxBufferData(), bytesTransferred);

    // start read TLV from rxBuffer
    size_t rxReadOffset = tlvStartOffset;
    size_t tlvSize = findNextTlv(rxReadOffset, bytesTransferred);
    link_prober::Tlv *tlvPtr = reinterpret_cast<link_prober::Tlv *> (getRxBufferData() + rxReadOffset);
    EXPECT_TRUE(tlvSize == tlvCommandSize);
    EXPECT_TRUE(tlvPtr->tlvhead.type == link_prober::TlvType::TLV_COMMAND);
    EXPECT_TRUE(tlvPtr->tlvhead.length == htons(1));
    EXPECT_TRUE(tlvPtr->command == static_cast<uint8_t> (link_prober::Command::COMMAND_SWITCH_ACTIVE));
    rxReadOffset += tlvSize;

    tlvSize = findNextTlv(rxReadOffset, bytesTransferred);
    tlvPtr = reinterpret_cast<link_prober::Tlv *> (getRxBufferData() + rxReadOffset);
    EXPECT_TRUE(tlvSize == tlvSentinelSize);
    EXPECT_TRUE(tlvPtr->tlvhead.type == link_prober::TlvType::TLV_SENTINEL);
    EXPECT_TRUE(tlvPtr->tlvhead.length == 0);
    rxReadOffset += tlvSize;

    tlvSize = findNextTlv(rxReadOffset, bytesTransferred);
    EXPECT_TRUE(tlvSize == 0);
}

TEST_F(LinkProberTest, ReadWriteVariableSizedTlv)
{
    initializeSendBuffer();
    size_t tlvStartOffset = sizeof(ether_header) + sizeof(iphdr) + sizeof(icmphdr) + sizeof(link_prober::IcmpPayload);
    // check initial tx buffer packet size
    EXPECT_TRUE(getTxPacketSize() == tlvStartOffset + sizeof(link_prober::TlvHead));

    // build txBuffer
    resetTxBufferTlv();
    std::vector<size_t> paddingSizes{0, 1, 2, 3};
    for (const size_t &paddingSize : paddingSizes) {
        size_t tlvSize = appendTlvDummy(paddingSize, paddingSize);
        EXPECT_TRUE(tlvSize == (sizeof(link_prober::TlvHead) + sizeof(uint32_t) + paddingSize));
    }

    // build rxBuffer
    size_t bytesTransferred = getTxPacketSize();
    memcpy(getRxBufferData(), getTxBufferData(), bytesTransferred);

    // start read TLV from rxBuffer
    size_t rxReadOffset = tlvStartOffset;
    for (const size_t &paddingSize : paddingSizes) {
        size_t tlvSize = findNextTlv(rxReadOffset, bytesTransferred);
        link_prober::Tlv *tlvPtr = reinterpret_cast<link_prober::Tlv *> (getRxBufferData() + rxReadOffset);
        EXPECT_TRUE(tlvSize == (sizeof(link_prober::TlvHead) + sizeof(uint32_t) + paddingSize));

        uint32_t *seqNoPtr = reinterpret_cast<uint32_t *> (tlvPtr->data + paddingSize);
        EXPECT_TRUE(ntohl(*seqNoPtr) == paddingSize);
        rxReadOffset += tlvSize;
    }

    EXPECT_TRUE(findNextTlv(rxReadOffset, bytesTransferred) == 0);
}

TEST_F(LinkProberTest, ConstructionRequiresSelectedFamilyLoopbacks)
{
    auto createProber = [&]() {
        return std::make_unique<link_prober::LinkProberSw>(
            const_cast<common::MuxPortConfig &>(mFakeMuxPort.getMuxPortConfig()),
            mIoService, mFakeMuxPort.getLinkProberStateMachinePtr());
    };
    EXPECT_NO_THROW(createProber());

    auto endpoint = boost::asio::ip::make_address("fc02:1001::2");
    auto loopback = boost::asio::ip::make_address("fc02:1000::1");
    auto loopback3 = boost::asio::ip::make_address("fc02:1002::1");
    auto unspecified = boost::asio::ip::make_address("::");
    mFakeMuxPort.setServerIpv4Address(endpoint);
    EXPECT_THROW(createProber(), common::ConfigNotFoundException);
    mMuxConfig.setLoopbackIpv6Address(loopback);
    EXPECT_THROW(createProber(), common::ConfigNotFoundException);
    mMuxConfig.setLoopbackIpv6Address(unspecified);
    mMuxConfig.setLoopback3Ipv6Address(loopback3);
    EXPECT_THROW(createProber(), common::ConfigNotFoundException);
    mMuxConfig.setLoopbackIpv6Address(loopback);
    EXPECT_NO_THROW(createProber());
}

TEST_F(LinkProberTest, InitializeException)
{
    // Force the real socket call to fail even when the test container has
    // CAP_NET_RAW. Restore the process limit on every test exit.
    struct rlimit original;
    ASSERT_EQ(getrlimit(RLIMIT_NOFILE, &original), 0);
    struct RestoreLimit {
        struct rlimit saved;
        ~RestoreLimit() { EXPECT_EQ(setrlimit(RLIMIT_NOFILE, &saved), 0); }
    } restore{original};
    struct rlimit exhausted = original;
    exhausted.rlim_cur = 0;
    ASSERT_EQ(setrlimit(RLIMIT_NOFILE, &exhausted), 0);
    EXPECT_THROW(initialize(), common::SocketErrorException);
}

TEST_F(LinkProberTest, LogErrorCodeMessage)
{
    EXPECT_THROW(simulateBadFileDescriptor(), boost::system::system_error);

    try {
        simulateBadFileDescriptor();
    } catch (const boost::system::system_error& e) {
        EXPECT_EQ(e.code().value(), boost::system::errc::bad_file_descriptor);
        EXPECT_EQ(e.code().message(), "Bad file descriptor");
    }
}
} /* namespace test */
