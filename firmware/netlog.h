//
// netlog.h
//
// Event log output: UDP datagrams to a PC on the LAN
//
// Enginornium - bare-metal firmware for the Norns Shield XL
// Copyright (C) 2026  Open Audio Tools contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
#ifndef _enginornium_netlog_h
#define _enginornium_netlog_h

#include "eventlog.h"
#include <circle/net/netsubsystem.h>
#include <circle/net/socket.h>
#include <circle/net/ipaddress.h>
#include <circle/types.h>

/// \brief Sends log lines as UDP datagrams (whole lines, up to DatagramSize
///	   bytes each) to a fixed address. Lines are buffered until the network
///	   is up (DHCP bound), then sent from the core 0 main loop.
///
/// Receive on the PC with scripts/netlog.py.
class CNetLog : public CLogSink
{
public:
	static const unsigned DatagramSize = 1400;	// fits one Ethernet frame
	static const unsigned MaxDatagramsPerService = 4;

public:
	CNetLog (CNetSubSystem *pNet);
	~CNetLog (void);

	/// \param pServerIP IPv4 address of the PC (4 bytes)
	void Initialize (const u8 *pServerIP, u16 usPort);

	boolean IsEnabled (void) const		{ return m_bEnabled; }

	void AddLine (const char *pLine, unsigned nLength);
	void Service (void);

private:
	CNetSubSystem *m_pNet;
	CSocket *m_pSocket;

	boolean m_bEnabled;
	CIPAddress m_ServerIP;
	u16 m_usPort;

	CLogBuffer m_Buffer;
	char m_Datagram[DatagramSize];
};

#endif
