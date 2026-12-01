//
// netlog.cpp
//
// Enginornium - bare-metal firmware for the Norns Shield XL
// Copyright (C) 2026  Open Audio Tools contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
#include "config.h"

#ifdef NET_LOG_SERVER

#include "netlog.h"
#include <circle/net/in.h>
#include <circle/logger.h>
#include <circle/string.h>
#include <assert.h>

LOGMODULE ("netlog");

CNetLog::CNetLog (CNetSubSystem *pNet)
:	m_pNet (pNet),
	m_pSocket (nullptr),
	m_bEnabled (FALSE),
	m_usPort (0)
{
	assert (m_pNet != nullptr);
}

CNetLog::~CNetLog (void)
{
	delete m_pSocket;
	m_pSocket = nullptr;
}

void CNetLog::Initialize (const u8 *pServerIP, u16 usPort)
{
	assert (pServerIP != nullptr);

	m_ServerIP.Set (pServerIP);
	m_usPort = usPort;
	m_bEnabled = TRUE;
}

void CNetLog::AddLine (const char *pLine, unsigned nLength)
{
	if (m_bEnabled)
	{
		m_Buffer.AddLine (pLine, nLength);
	}
}

void CNetLog::Service (void)
{
	if (!m_bEnabled)
	{
		return;
	}

	if (m_pSocket == nullptr)
	{
		// Lines stay buffered until DHCP is bound
		if (!m_pNet->IsRunning ())
		{
			return;
		}

		m_pSocket = new CSocket (m_pNet, IPPROTO_UDP);
		if (m_pSocket->Connect (m_ServerIP, m_usPort) < 0)
		{
			delete m_pSocket;
			m_pSocket = nullptr;

			return;
		}

		CString IPString;
		m_pNet->GetConfig ()->GetIPAddress ()->Format (&IPString);
		LOGNOTE ("Network log from %s", (const char *) IPString);
	}

	for (unsigned i = 0; i < MaxDatagramsPerService; i++)
	{
		unsigned nLength = m_Buffer.CopyLines (m_Datagram, sizeof m_Datagram);
		if (nLength == 0)
		{
			break;
		}

		if (m_pSocket->Send (m_Datagram, nLength, MSG_DONTWAIT) < 0)
		{
			break;		// keep the lines, try again next time
		}

		m_Buffer.Consume (nLength);
	}
}

#endif	// NET_LOG_SERVER
