/******************************************************************************
 * Copyright (c) 2018 McAfee, LLC - All Rights Reserved.
 *****************************************************************************/

#include "include/BrokerSettings.h"
#include "include/Configuration.h"
#include "include/SimpleLog.h"
#include "serviceregistry/include/ServiceRegistry.h"
#include "message/include/DxlMessageConstants.h"
#include "message/include/DxlMessageService.h"
#include "message/handler/include/ServiceLookupHandler.h"
#include "core/include/CoreUtil.h"
#include "message/include/dxl_error_message.h"
#include "topicauthorization/include/topicauthorizationservice.h"
#include <cstring>

using namespace std;
using namespace dxl::broker;
using namespace dxl::broker::message;
using namespace dxl::broker::message::handler;
using namespace dxl::broker::core;
using namespace dxl::broker::service;


/** {@inheritDoc} */
bool ServiceLookupHandler::onStoreMessage(
    CoreMessageContext* context, struct cert_hashes* /*certHashes*/ ) const
{
    if( SL_LOG.isDebugEnabled() )
    {
        SL_START << "ServiceLookupHandler::onStoreMessage" << SL_DEBUG_END;
    }

    if( context->isDxlMessage() )
    {
        DxlMessage* dxlMessage = context->getDxlMessage();

        if( dxlMessage->isRequestMessage() && !context->isDxlBrokerServiceRequest() )
        {
            // Handle request messages unless they are being sent to local broker services
            return handleRequest( context, context->getDxlRequest() );
        }
        else if( ServiceRegistry::getInstance().isEventToRequestEnabled() &&
            dxlMessage->isEventMessage() && 
            !strcmp( dxlMessage->getSourceBrokerGuid(), BrokerSettings::getGuid() ) )
        {
            // If a service is registered that supports the transformation of an event into
            // a request, and this is the first broker visited, attempt to invoke the
            // service method (transform event, find service, invoke).
            return handleEvent( context, context->getDxlEvent() );
        }
        else if( dxlMessage->isErrorMessage() )
        {
            return handleErrorResponse( context, context->getDxlErrorResponse() );
        }
    }
    
    return true;
}

/** {@inheritDoc} */
serviceRegistrationPtr_t ServiceLookupHandler::findServiceForTopic(
    const char* topic, const char* targetServiceTenantGuid, const serviceFilter_t& filter ) const
{
    // Get the service registry
    ServiceRegistry& serviceRegistry = ServiceRegistry::getInstance();

    // Lookup the service for the specified topic
    serviceRegistrationPtr_t service = serviceRegistry.getNextService( topic, targetServiceTenantGuid, filter );

    //
    // TODO: If no services are registered with wildcards, we can eliminate the following
    // code (optimization).
    //

    // Wildcard based service lookup
    if( !service.get() )
    {
        // Attempt to find service based on wildcards (# at the end)
        char* wcTopic = CoreUtil::iterateWildcardBegin( topic );
        while( CoreUtil::iterateWildcardNext( wcTopic ) )
        {
            service = serviceRegistry.getNextService( wcTopic, targetServiceTenantGuid, filter );
            if( service.get() )
            {
                // Found a service, stop looking
                break;
            }
        }
        CoreUtil::iterateWildcardEnd( wcTopic );
    }
    
    return service;
}

/** {@inheritDoc} */
bool ServiceLookupHandler::handleRequest( const CoreMessageContext* context, DxlRequest* dxlRequest ) const
{
    const char* serviceId = dxlRequest->getDestinationServiceId();
        
    // Determine whether the request has a service identifier
    bool hasServiceId = ( serviceId && ( strlen( serviceId ) > 0 ) );
            
    // Determine if the request has routing information
    bool hasRoutingInformation = hasServiceId &&
        dxlRequest->getDestinationClientGuids() &&
        dxlRequest->getDestinationBrokerGuids();
    
    if( !hasRoutingInformation )
    {
        // The tenant GUID to find the service for.
        const char* clientTenantGuid = dxlRequest->getSourceTenantGuid();
        serviceRegistrationPtr_t service;
    
        if( hasServiceId )
        {
              // A service identifier was specified, but the routing information has not been 
            // set. Lookup the service taking into account the tenant GUID.
            service = ServiceRegistry::getInstance().findService( serviceId, clientTenantGuid );
            if( !service.get() )
            {
                if( BrokerSettings::isMultiTenantModeEnabled() )
                {
                    // This is a bit of a hack. In multi-tenant mode, it is possible that you
                    // could have the ability to invoke a service, but specify a service 
                    // identifier that is associated with another tenant. If this occurs, 
                    // the service would be unregistered. Clearing the service identifier when
                    // specified explicitly will prevent this from happening.
                    dxlRequest->setDestinationServiceId( "" );
                }
            }
        }
        else
        {
            // Get the next service for the topic and tenant GUID.
            service = findServiceForTopic( context->getTopic(), clientTenantGuid );
        }

        if( service.get() )
        {
            // Set the routing information
            dxlRequest->setDestinationBrokerGuid( service->getBrokerGuid().c_str() );
            dxlRequest->setDestinationClientGuid( service->getClientInstanceGuid().c_str() );
            dxlRequest->setDestinationServiceId( service->getServiceGuid().c_str() );                
        }
        else
        {
            // Send service not found error message
            DxlMessageService::getInstance().sendServiceNotFoundErrorMessage( dxlRequest );
            return false;
        }
    }

    return true;
}

/** {@inheritDoc} */
bool ServiceLookupHandler::isEventToRequestAllowed(
    const serviceRegistrationPtr_t& service, const std::set<std::string>& mappedTopics,
    const std::string& prefix, const char* eventTopic, DxlEvent* dxlEvent ) const
{
    // In multi-tenant mode only services of the operator can ask for a transformation
    const bool isMultiTenant = BrokerSettings::isMultiTenantModeEnabled();
    if( isMultiTenant && !service->isOps() )
    {
        return false;
    }

    // The service receiving the request must have asked for this very transformation itself.
    // Otherwise a client could direct events at the service of someone else.
    const unordered_map<std::string, std::string>& metaData = service->getMetaData();
    auto servicePrefix = metaData.find( EVENT_TO_REQUEST_PREFIX_PROP );
    if( servicePrefix == metaData.end() || servicePrefix->second != prefix )
    {
        return false;
    }

    bool hasTopic = false;
    const size_t topicPropLen = strlen( EVENT_TO_REQUEST_TOPIC_PROP );
    for( auto iter = metaData.begin(); !hasTopic && iter != metaData.end(); ++iter )
    {
        hasTopic = !strncmp( iter->first.c_str(), EVENT_TO_REQUEST_TOPIC_PROP, topicPropLen ) &&
            mappedTopics.count( iter->second ) > 0;
    }
    if( !hasTopic )
    {
        return false;
    }

    // An event sent to specific brokers, clients or tenants must not reach anyone else
    // (see MessageRoutingHandler)
    const unordered_set<std::string>* brokerGuids = dxlEvent->getDestinationBrokerGuids();
    if( brokerGuids && !brokerGuids->count( service->getBrokerGuid() ) )
    {
        return false;
    }
    const unordered_set<std::string>* clientGuids = dxlEvent->getDestinationClientGuids();
    if( clientGuids && !clientGuids->count( service->getClientGuid() ) &&
        !clientGuids->count( service->getClientInstanceGuid() ) )
    {
        return false;
    }
    const unordered_set<std::string>* tenantGuids =
        isMultiTenant ? dxlEvent->getDestinationTenantGuids() : NULL;
    if( tenantGuids && !tenantGuids->count( service->getClientTenantGuid() ) )
    {
        return false;
    }

    // The request carries the payload of the event, so the client hosting the service must be
    // authorized to receive the event.
    const std::shared_ptr<TopicAuthorizationService> authService = TopicAuthorizationService::Instance();
    return service->isManagedClient() ?
        authService->isAuthorizedToSubscribe( service->getClientGuid(), eventTopic ) :
        authService->isAuthorizedToSubscribe( service->getCertificatesUtHash(), eventTopic );
}

/** {@inheritDoc} */
bool ServiceLookupHandler::handleEvent( CoreMessageContext* context, DxlEvent* dxlEvent ) const
{
    const char* eventTopic = context->getTopic();

    // Broker events are never transformed, not even if they match a wildcard ("/mcafee/#")
    if( !strncmp( eventTopic, DXL_BROKER_EVENT_PREFIX, DXL_BROKER_EVENT_PREFIX_LEN ) )
    {
        return true;
    }

    // Collect the prefixes for the event: those of its topic and those of the wildcards matching it
    ServiceRegistry& serviceRegistry = ServiceRegistry::getInstance();
    std::set<std::string> mappedTopics;
    std::set<std::string> prefixes = serviceRegistry.getRequestPrefixesForEvent( eventTopic );
    if( !prefixes.empty() )
    {
        mappedTopics.insert( eventTopic );
    }
    char* wcTopic = CoreUtil::iterateWildcardBegin( eventTopic );
    while( CoreUtil::iterateWildcardNext( wcTopic ) )
    {
        const std::set<std::string> wcPrefixes = serviceRegistry.getRequestPrefixesForEvent( wcTopic );
        if( !wcPrefixes.empty() )
        {
            mappedTopics.insert( wcTopic );
            prefixes.insert( wcPrefixes.begin(), wcPrefixes.end() );
        }
    }
    CoreUtil::iterateWildcardEnd( wcTopic );

    // One request per prefix, so that a registration cannot take the events away from the services
    // registered with another prefix
    for( auto prefix = prefixes.begin(); prefix != prefixes.end(); ++prefix )
    {
        const std::string requestTopic = *prefix + eventTopic;

        // The broker itself sends the request. Never let a client use that to invoke the services
        // of the broker, or to send to the topics reserved for the broker and for client responses.
        if( !strncmp( requestTopic.c_str(), DXL_BROKER_REQUEST_PREFIX, DXL_BROKER_REQUEST_PREFIX_LEN ) ||
            !strncmp( requestTopic.c_str(), DXL_BROKER_EVENT_PREFIX, DXL_BROKER_EVENT_PREFIX_LEN ) ||
            !strncmp( requestTopic.c_str(), DXL_CLIENT_PREFIX, DXL_CLIENT_PREFIX_LEN ) )
        {
            continue;
        }

        serviceRegistrationPtr_t service = findServiceForTopic(
            requestTopic.c_str(), dxlEvent->getSourceTenantGuid(),
            [&]( const serviceRegistrationPtr_t& candidate )
            {
                return isEventToRequestAllowed( candidate, mappedTopics, *prefix, eventTopic, dxlEvent );
            } );

        if( service.get() )
        {
            // Create the response topic for the invoking client
            string responseTopic( DXL_CLIENT_PREFIX );
            responseTopic += dxlEvent->getSourceClientId();

            // Create request for event
            std::shared_ptr<DxlRequest> request = 
                DxlMessageService::getInstance().createRequest( dxlEvent->getMessageId(), responseTopic.c_str() );
            request->setSourceBrokerGuid( dxlEvent->getSourceBrokerGuid() );
            request->setSourceClientId( dxlEvent->getSourceClientId() );
            request->setSourceClientInstanceId( dxlEvent->getSourceClientInstanceId() );
            request->setSourceTenantGuid( dxlEvent->getSourceTenantGuid() );
            request->setDestinationBrokerGuid( service->getBrokerGuid().c_str() );
            request->setDestinationClientGuid( service->getClientInstanceGuid().c_str() );
            request->setDestinationServiceId( service->getServiceGuid().c_str() );

            const unsigned char* payload;
            size_t payloadLen;
            dxlEvent->getPayload( &payload, &payloadLen );
            request->setPayload( payload, payloadLen );

            // Send the request
            DxlMessageService::getInstance().sendMessage( requestTopic.c_str(), *(request.get()) );
        }
        else if( SL_LOG.isDebugEnabled() )
        {
            SL_START << "No service may receive the event as a request: " << requestTopic << SL_DEBUG_END;
        }
    }

    return true;
}

/** {@inheritDoc} */
bool ServiceLookupHandler::handleErrorResponse( 
    CoreMessageContext* context, DxlErrorResponse* errorResponse ) const
{
    // If the fabric service is unavailable, remove from the service registry
    if( errorResponse->getErrorCode() == FABRICSERVICEUNAVAILABLE )
    {
        const char* serviceId = errorResponse->getDestinationServiceId();
        if( serviceId && ( strlen( serviceId ) > 0 ) )
        {
            serviceRegistrationPtr_t service =
                ServiceRegistry::getInstance().findService( serviceId );
            if( service.get() )
            {
                if( context->isSourceBridge() ||
                    ( context->getContextFlags() & DXL_FLAG_LOCAL ) ||
                    ( service->getClientGuid() == context->getCanonicalSourceId() ) ||
                    ( service->getClientInstanceGuid() == context->getSourceId() ) )
                {
                    // Unregister the service
                    ServiceRegistry::getInstance().unregisterService( serviceId );
                }
                else if( SL_LOG.isWarnEnabled() )
                {
                    SL_START << "Ignoring unauthorized FABRICSERVICEUNAVAILABLE for service "
                        << serviceId << " from client " << context->getSourceId() << SL_WARN_END;
                }
            }
        }
    }

    return true;
}
