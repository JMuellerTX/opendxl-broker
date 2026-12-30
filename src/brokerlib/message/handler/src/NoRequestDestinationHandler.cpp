/******************************************************************************
 * Copyright (c) 2018 McAfee, LLC - All Rights Reserved.
 *****************************************************************************/

#include "include/BrokerSettings.h"
#include "include/SimpleLog.h"
#include "brokerregistry/include/brokerregistry.h"
#include "message/include/DxlMessageService.h"
#include "message/handler/include/NoRequestDestinationHandler.h"
#include "serviceregistry/include/ServiceRegistry.h"
#include <cstring>
#include <memory>

using namespace std;
using namespace dxl::broker;
using namespace dxl::broker::message::handler;
using namespace dxl::broker::core;
using namespace dxl::broker::message;
using namespace dxl::broker::service;

/**
 * Returns whether the service a request was sent to no longer exists, given that the request had no
 * destination. That is only the case if the service would have received the request otherwise. The
 * client chooses the topic of the request, the service and other destinations independently of each
 * other. So it must not be possible to remove the service of someone else with a request that does
 * not match it.
 *
 * @param   context The message context
 * @param   request The request
 * @param   service The registration of the service that the request names
 * @return  Whether the service the request was sent to no longer exists
 */
static bool isServiceGone(
    const CoreMessageContext* context, DxlRequest* request, const serviceRegistrationPtr_t& service )
{
    if( context->isDxlBrokerServiceRequest() )
    {
        return false;
    }

    // Was the request routed to the client that currently hosts the service?
    const unordered_set<std::string>* brokerGuids = request->getDestinationBrokerGuids();
    const unordered_set<std::string>* clientGuids = request->getDestinationClientGuids();
    if( ( brokerGuids && !brokerGuids->count( service->getBrokerGuid() ) ) ||
        ( clientGuids && !clientGuids->count( service->getClientInstanceGuid() ) &&
            !clientGuids->count( service->getClientGuid() ) ) )
    {
        return false;
    }

    // Is the service available for the tenant, and was the request sent to the tenant of the service?
    if( BrokerSettings::isMultiTenantModeEnabled() )
    {
        const unordered_set<std::string>* tenantGuids = request->getDestinationTenantGuids();
        if( !service->isServiceAvailable( request->getSourceTenantGuid() ) ||
            ( tenantGuids && !tenantGuids->count( service->getClientTenantGuid() ) ) )
        {
            return false;
        }
    }

    // Does the service offer the topic, and may its client receive it?
    return service->hasRequestChannelFor( context->getTopic() ) &&
        service->isAuthorizedToReceive( context->getTopic() );
}

/** {@inheritDoc} */
void NoRequestDestinationHandler::onFinalizeMessage(
    CoreMessageContext* context ) const
{
    if( SL_LOG.isDebugEnabled() )
    {
        SL_START << "NoRequestDestinationHandler::onInsertMessage: topic="
            << context->getTopic() << ", isDxlMessage=" << context->isDxlMessage() 
            << ", destCount=" << context->getDestinationCount() << SL_DEBUG_END;
    }

    // If it is a DXL message and it was not sent to a destination
    if( context->isServiceNotFoundMessageEnabled() &&
        context->getDestinationCount() == 0 && 
        context->isDxlMessage() && 
        context->isMessageInsertEnabled() )
    {
        // Get the DXL message
        DxlMessage* message = context->getDxlMessage();

        // Only check for request messages
        if( message->isRequestMessage() )
        {
            if( SL_LOG.isDebugEnabled() )
            {
                SL_START << "Unable to find service for channel: topic="
                    << context->getTopic() << ", isDxlMessage=" << context->isDxlMessage()  
                    << SL_DEBUG_END;
            }

            // Remove the service if it is gone. That has to happen right now, and not once the error
            // message is processed: the service could be registered again in between.
            DxlRequest* request = context->getDxlRequest();
            ServiceRegistry& serviceRegistry = ServiceRegistry::getInstance();
            const char* serviceId = request->getDestinationServiceId();
            serviceRegistrationPtr_t service = serviceRegistry.findService( serviceId ? serviceId : "" );
            // (In multi-tenant mode a client must not learn whether another tenant has the service)
            bool isServiceUnknown = !service.get() &&
                ( context->isSourceBridge() || !BrokerSettings::isMultiTenantModeEnabled() );
            if( service.get() && isServiceGone( context, request, service ) )
            {
                serviceRegistry.unregisterService( service->getServiceGuid() );
                isServiceUnknown = true;
            }

            // Send service not found error message
            DxlMessageService::getInstance().sendServiceNotFoundErrorMessage( request, isServiceUnknown );
        }
    }
}
