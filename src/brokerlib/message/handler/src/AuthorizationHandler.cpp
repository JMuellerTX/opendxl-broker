/******************************************************************************
 * Copyright (c) 2018 McAfee, LLC - All Rights Reserved.
 *****************************************************************************/

#include "include/SimpleLog.h"
#include "include/BrokerSettings.h"
#include "message/include/DxlMessageConstants.h"
#include "message/handler/include/AuthorizationHandler.h"
#include "DxlFlags.h"
#include "LogLimiter.h"
#include <cstring>
#include <sstream>

using namespace std;
using namespace dxl::broker;
using namespace dxl::broker::message::handler;
using namespace dxl::broker::core;
using dxl::broker::common::LogLimiter;

/**
 * Logs that a message was rejected. A client can cause that for as many messages as it likes, so
 * not each of them is logged (unless debug logging is enabled).
 *
 * @param   action What the client is not authorized for
 * @param   clientId The identifier of the client
 * @param   topic The topic
 * @param   limiter Limits how often this is logged
 */
static void logNotAuthorized( const char* action, const char* clientId, const char* topic, LogLimiter& limiter )
{
    const unsigned long count = limiter.hit();
    if( SL_LOG.isInfoEnabled() && ( count > 0 || SL_LOG.isDebugEnabled() ) )
    {
        std::stringstream since;
        if( count > 1 )
        {
            since << ", " << count << " messages since the last report";
        }
        SL_START << "Not authorized for " << action << ": " << clientId << " ("
            << dxl::broker::common::toLogText( topic ) << ")" << since.str() << SL_INFO_END;
    }
}

/** {@inheritDoc} */
bool AuthorizationHandler::isAuthorizedToSend(
    const char* canonicalSourceId, bool isBridge, uint8_t contextFlags, const char* topic,
    struct cert_hashes *certHashes ) const
{
    // Swap the identifier if applicable for local connections
    const char* clientSourceId = ( (contextFlags & DXL_FLAG_LOCAL) ? BrokerSettings::getGuid() : canonicalSourceId );

    return isBridge ||
        ( ( contextFlags & DXL_FLAG_MANAGED ) ?
            m_authService->isAuthorizedToPublish( clientSourceId, topic ) :
            m_authService->isAuthorizedToPublish( certHashes, topic ) );
}

/** {@inheritDoc} */
bool AuthorizationHandler::onPublishMessage(
    const char* /* sourceId */, const char* canonicalSourceId, bool isBridge, uint8_t contextFlags, const char* topic,
    struct cert_hashes *certHashes ) const
{
    // Swap the identifier if applicable for local connections
    const char* clientSourceId = ( (contextFlags & DXL_FLAG_LOCAL) ? BrokerSettings::getGuid() : canonicalSourceId );

    bool authorized = isAuthorizedToSend( canonicalSourceId, isBridge, contextFlags, topic, certHashes );

    if( !authorized ) 
    {
        static LogLimiter limiter( LogLimiter::LEVEL_INFO, "messages not authorized for send" );
        logNotAuthorized( "send", clientSourceId, topic, limiter );
    }

    return authorized;
}

/** {@inheritDoc} */
bool AuthorizationHandler::onInsertMessage(
    CoreMessageContext* context, const char* /*destId*/, const char* canonicalDestId, bool isBridge,
    uint8_t contextFlags, const char* /*targetTenantGuid*/, struct cert_hashes *certHashes,
    bool* /*isClient*/, unsigned char** /*clientMessage*/, size_t* /*clientMessageLen*/ ) const
{
    // Swap the identifier if applicable for local connections
    const char* clientDestId = ( (contextFlags & DXL_FLAG_LOCAL) ? BrokerSettings::getGuid() : canonicalDestId );

        
    bool authorized = ( isBridge || 
        ( ( contextFlags & DXL_FLAG_MANAGED ) ?
            m_authService->isAuthorizedToSubscribe( clientDestId, context->getTopic() ) :
            m_authService->isAuthorizedToSubscribe( certHashes, context->getTopic() ) ) );

    if( !authorized ) 
    {
        static LogLimiter limiter( LogLimiter::LEVEL_INFO, "messages not authorized for receive" );
        logNotAuthorized( "receive", clientDestId, context->getTopic(), limiter );
    }

    return authorized;
}
