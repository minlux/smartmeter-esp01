//---------------------------------------------------------------------------------------------------------------------
/*!
   \file
   \brief Object Orientated Interface for Mongoose.
*/
//---------------------------------------------------------------------------------------------------------------------
#ifndef MONGOOSE_OOI_H_
#define MONGOOSE_OOI_H_

//config flags
#define MONGOOSE_OOI_CJSON_PTR_SUPPORT       //http put/post of cjson_ptr objects

/* -- Includes ------------------------------------------------------------ */
#include <stdint.h>
#include <stdio.h> //FILE
#include <string.h> //strlen
#include <sys/time.h> //struct timeval
#include "mongoose.h"


#ifdef MONGOOSE_OOI_CJSON_PTR_SUPPORT
   #include "cjson_ptr.h" //optional
#endif




/* -- Defines ------------------------------------------------------------- */
#define MONGOOSE_OOI_HEADER_CONTENT_LENGTH_0                       "Content-Length: 0\r\n"
#define MONGOOSE_OOI_HEADER_ACCESS_CONTROL_CORS                    "Access-Control-Allow-Origin: *\r\n"
#define MONGOOSE_OOI_HEADER_ACCESS_CONTROL_CORS_CONTENT_LENGTH_0   "Access-Control-Allow-Origin: *\r\nContent-Length: 0\r\n"



/* -- Types --------------------------------------------------------------- */
namespace Mongoose
{
   class Connection;
   class HttpConnection;
   class HttpServer;
   class WsConnection;
   class SseConnection;
   class MqttClient;

   class Manager
   {
   friend class Connection;
   friend class HttpConnection;
   friend class HttpServer;
   friend class WsConnection;
   friend class MqttClient;


   public:
      int init(unsigned int taskPrio, unsigned int stackSize);

      //factory functions
      //open for raw socket communication
      inline Connection * sock_connect(const char * url, const char * tlsRootCA = nullptr)
      {
         return _connect(url, tlsRootCA, &mg_connect);
      }
      //open for http communication
      HttpConnection * http_connect(const char * url, const char * tlsRootCA = nullptr)
      {
         return (HttpConnection *)_connect(url, tlsRootCA, &mg_http_connect);
      }
      //open websocket communication
      WsConnection * ws_connect(const char * url, const char * tlsRootCA = nullptr)
      {
         return (WsConnection *)_connect(url, tlsRootCA, &mg_connect);
      }


      //install a http server, that listens to the given port
      HttpServer * http_listen(unsigned int port, const char * cert = nullptr, const char * privateKey = nullptr);

      //query time from ntp server (will return unix timestamp (seconds since 1.1.1970))
      //url shall be something like that: udp://ptbtime1.ptb.de:123
      //if url is null, then "udp://time.google.com:123" is used!
      int sntp_get_time(const char * url, struct timeval * tv);

      //install timer callbacks
      typedef void (*Timer_t)(void * arg);
      int setOneshotTimer(unsigned int delay1ms, Timer_t timer, void * arg = nullptr); //delay must not be 0!
      int setCyclicTimer(unsigned int cycle1ms, Timer_t timer, void * arg = nullptr);  //cycle must not be 0!


      //helper functions
      inline struct mg_mgr * mgr() { return &manager; } //helper to get access to low level mongoose manager
      void lock();
      void unlock();

      //helper function
      static inline bool isSecure(const char * url) { return mg_url_is_ssl(url); }

   private:
      typedef struct mg_connection * (*mg_connect_fn)(struct mg_mgr *, const char *url, mg_event_handler_t fn, void *fn_data); //typedef of the connect function to be used
      Connection * _connect(const char * url, const char * tlsRootCA, mg_connect_fn connector);

      static void loop(void * thiz);
      void _loop();

   private:
      void * task;
      void * mutex;
      struct mg_mgr manager;
   };


   //low level socket connection
   class Connection
   {
   friend class Manager;
   friend class HttpConnection;
   friend class WsConnection;
   friend class SseConnection;

   private:
      Connection() = default; //let the compiler generate the default constructor
      Connection(Manager * manager, struct mg_connection * connection); //private, as user shall use the factory function Manager::connect()!

   public:
      ~Connection();
      int send(const void * data, unsigned int len);
      int recv(void * buffer, unsigned int size);

   private:
      static void eventHandler(struct mg_connection * connection, int event, void * data, void * thiz);
      void _eventHandler(int id, void * data);

      void close(); //private, as user shall delete the connection object to close the connection

   protected:
      typedef struct
      {
         uint32_t id;
         void * data;
      } Event_t;

      typedef struct
      {
         const char * url;
         bool secure;
         const char * tlsRootCA;
      } ConnectParams_t;


      Manager * manager;
      struct mg_connection * connection;
      void * queue;
      ConnectParams_t * connectParams;
   };



   class HttpConnection : private Connection
   {
   // friend class Manager;


   public:
      //Attention: The data of a response object is valid only, as long as the respective HttpConnection is open!!!
      class Response : protected mg_http_message
      {
      friend class HttpConnection;

      public:
         inline int code() const { return atoi(message.ptr + 9); } //return the HTTP status code
         inline const struct mg_str * header(const char * key) const { return mg_http_get_header((struct mg_http_message *)this, key); }
         inline const void * payload() const { return body.ptr; }; //zero termination is ensured!
         inline unsigned int length() const  { return body.len; }; //body length (should be equals to content-length)
         inline const char * raw() const { return message.ptr; } //raw access to all data

         //to be used in context of a ChunkRecv_t callback, to get chunk data and length
         inline const void * chunk()  const { return mg_http_message::chunk.ptr; }; //zero termination is *NOT* ensured!
         inline unsigned int chklen() const { return mg_http_message::chunk.len; }; //length of the chunk

         /* in method steht "HTTP/1.1" also die version */
         /* status (zb OK oder Not Found) string is available in proto */
         /* in uri steht der status-code als sting */
         /* body->len is bei chunked transfer auf -1 */
         /* head zeigt auf alle header */
         /* message zeigt auf die ganze message */
      };




      typedef unsigned int (*ChunkSend_t)(void * arg, void * buffer, unsigned int size);
      typedef void (*ChunkRecv_t)(void * arg, const Response * res);

      //this is just a "do nothing" function, of type ChunkRecv_t to be used with the get() or request() function
      static void _recvNull(void * arg, const Mongoose::HttpConnection::Response * res)
      {
         (void)arg;
         (void)res;
      }

   private:
      HttpConnection(); //private, as user shall use the factory function Manager::http_connect()!


   public:
      //HTTP requests
      int get(const char * url, const char * header = nullptr)
      {
         return request(_GET_, url, header);
      }

      int get(const char * url, const char * header, ChunkRecv_t _recv, void * arg)
      {
         return request(_GET_, url, header, nullptr, _recv, arg);
      }


      int del(const char * url, const char * header = nullptr)
      {
         return request(_DEL_, url, header);
      }


      int put(const char * url, const char * header, const void * body, unsigned int len)
      {
         return request(_PUT_, url, header, body, len);
      }

      int put(const char * url, const char * header, ChunkSend_t send, void *arg)
      {
         return request(_PUT_, url, header, send, nullptr, arg);
      }

#ifdef MONGOOSE_OOI_CJSON_PTR_SUPPORT
      int put(const char * url, const char * header, const ConstCjsonPtr& json)
      {
         return request(_PUT_, url, header, json);
      }
#endif


      int post(const char * url, const char * header, const void * body, unsigned int len)
      {
         return request(_POST_, url, header, body, len);
      }

      int post(const char * url, const char * header, ChunkSend_t send, void *arg)
      {
         return request(_POST_, url, header, send, nullptr, arg);
      }

#ifdef MONGOOSE_OOI_CJSON_PTR_SUPPORT
      int post(const char * url, const char * header, const ConstCjsonPtr& json)
      {
         return request(_POST_, url, header, json);
      }
#endif


      int patch(const char * url, const char * header, const void * body, unsigned int len)
      {
         return request(_PATCH_, url, header, body, len);
      }

      int patch(const char * url, const char * header, ChunkSend_t send, void *arg)
      {
         return request(_PATCH_, url, header, send, nullptr, arg);
      }

#ifdef MONGOOSE_OOI_CJSON_PTR_SUPPORT
      int patch(const char * url, const char * header, const ConstCjsonPtr& json)
      {
         return request(_PATCH_, url, header, json);
      }
#endif

      //receive entire http response; Return HTTP status code (or negative)
      int recv(Response * response = nullptr); //ATTENTION the data given by the Response object are only valid, as long as the HttpConnection object exists!


   // private:
      //headers must be either null or a string-sequence of tokens like "key: value\r\n".
      int request(const char * method, const char * url, const char * header,
                  const void * body = nullptr, unsigned int len = 0);
      int request(const char * method, const char * url, const char * header, ChunkSend_t send, ChunkRecv_t recv, void * arg); //use this for big data, to keep dynamic memory usage minimal!
#ifdef MONGOOSE_OOI_CJSON_PTR_SUPPORT
      int request(const char * method, const char * url, const char * header, const ConstCjsonPtr& json);
#endif


   // private:
      static constexpr const char * const _GET_  = "GET";
      static constexpr const char * const _DEL_  = "DELETE";
      static constexpr const char * const _PUT_  = "PUT";
      static constexpr const char * const _POST_ = "POST";
      static constexpr const char * const _PATCH_ = "PATCH";
      static constexpr const char * const _OPTIONS_ = "OPTIONS";
   };



   class HttpServer
   {
   friend class Manager;

   public:
      class Route; //forward declaration

      //Request
      class Request : public mg_http_message
      {
      public:
         inline const struct mg_str * methode() { return &method; }
         inline const struct mg_str * url() { return &uri; }
         char * param(const Route * route, char * buffer, unsigned int size); //get path parameter (matched by '*' or '#' of route url) into the buffer (of given size); return buffer on success, nullptr otherwise
         // const struct mg_str * query_(const char * key, struct mg_str * val); //get value of query parameter (into val)
         char * query_(const char * key, char * buffer, unsigned int size); //get value of query parameter, decoded into the buffer (of given size); return buffer on success, nullptr otherwise
         inline const struct mg_str * header(const char * key) { return mg_http_get_header(this, key); } //get value of header
         inline const void * payload() { return body.ptr; }; //zero termination is ensured!
         inline int length() { return body.len; }; //body length (should be equals to content-length)
         inline const char * raw() { return message.ptr; } //raw access to all data

         //to be used when the request is processed in chunkes (see HANDLER_FLAGS_RECV_CHUNKED)
         inline const void * chunk()  const { return mg_http_message::chunk.ptr; }; //zero termination is *NOT* ensured!
         inline unsigned int chklen() const { return mg_http_message::chunk.len; }; //length of the chunk
      };


      //Response
      class Response : public mg_connection
      {
      public:
         int reply(const char * status, const char * header = nullptr, const void * body = nullptr, unsigned int len = 0);
         inline int reply(unsigned int status, const char * header = nullptr, const void * body = nullptr, unsigned int len = 0)
         {
            return reply(getStatusByCode(status), header, body, len);
         }

         typedef unsigned int (*ChunkSend_t)(void * arg, void * buffer, unsigned int size);
         int reply(const char * status, const char * header, ChunkSend_t send, void * arg);
         inline int reply(unsigned int status, const char * header, ChunkSend_t send, void * arg)
         {
            return reply(getStatusByCode(status), header, send, arg);
         }

#ifdef MONGOOSE_OOI_CJSON_PTR_SUPPORT
         int reply(const char * status, const char * header, const ConstCjsonPtr& json);
         inline int reply(unsigned int status, const char * header, const ConstCjsonPtr& json)
         {
            return reply(getStatusByCode(status), header, json);
         }
         inline int replyJson(const ConstCjsonPtr& json) //shortcut
         {
            return reply(STATUS_200_OK, nullptr, json);
         }
#endif

         int replyText(const char * text); //shortcut


         //status codes
         //success
         static constexpr const char * const STATUS_200_OK = "200 OK";
         static constexpr const char * const STATUS_201_CREATED = "201 Created";
         static constexpr const char * const STATUS_202_ACCEPTED = "202 Accepted";
         //redirect
         static constexpr const char * const STATUS_301_MOVED_PERMANENTLY = "301 Moved Permanently";
         static constexpr const char * const STATUS_302_FOUND             = "302 Found"; //Moved Temporarily
         //client error
         static constexpr const char * const STATUS_400_BAD_REQUEST  = "400 Bad Request";
         static constexpr const char * const STATUS_401_UNAUTHORIZED = "401 Unauthorized";
         static constexpr const char * const STATUS_403_FORBIDDEN    = "403 Forbidden";
         static constexpr const char * const STATUS_404_NOT_FOUND    = "404 Not Found";
         static constexpr const char * const STATUS_406_NOT_ACCEPTABLE = "406 Not Acceptable";
         static constexpr const char * const STATUS_409_CONFLICT     = "409 Conflict";
         static constexpr const char * const STATUS_416_RANGE_NOT_SATISFIABLE = "416 Range Not Satisfiable";
         static constexpr const char * const STATUS_420_POLICY_NOT_FULFILLED  = "420 Policy Not Fulfilled";
         //server error
         static constexpr const char * const STATUS_500_INTERNAL_SERVER_ERROR = "500 Internal Server Error";
         static constexpr const char * const STATUS_501_NOT_IMPLEMENTED       = "501 Not Implemented";
         static constexpr const char * const STATUS_503_SERVICE_UNAVAILABLE   = "503 Service Unavailable";
         static constexpr const char * const STATUS_504_GATEWAY_TIMEOUT       = "504 Gateway Timeout";
         //proprietary
         static constexpr const char * const STATUS_900_UNDEFINED = "900 UNDEFINEND";

         //
         static constexpr const char * const HEADER_CONTENT_LENGTH_0 = MONGOOSE_OOI_HEADER_CONTENT_LENGTH_0;
         static constexpr const char * const HEADER_ACCESS_CONTROL_CORS = MONGOOSE_OOI_HEADER_ACCESS_CONTROL_CORS;
         static constexpr const char * const HEADER_ACCESS_CONTROL_CORS_CONTENT_LENGTH_0 = MONGOOSE_OOI_HEADER_ACCESS_CONTROL_CORS_CONTENT_LENGTH_0;

         //status by code
         const char * getStatusByCode(uint32_t code); //defaults to something like "123 _123_" if none of the known status codes (see above) is referenced

         //helper function
         static const char * getContentTypeByFileExtension(const char * filename); //defaults to "text/plain; charset=utf-8" if extension now or unknown extension
      };


   private:
      //HttpServer() = default; //let the compiler generate the default constructor
      HttpServer(Manager * manager, struct mg_connection * connection); //private, as user shall use the factory function Manager::http_connect()!

   public:
      ~HttpServer();

      void serveStatic(const char * directory /*, unsigned int permission*/); //path to directory -> enable/disable static file server; multiple calls overwrites previous setting; null disables static file server; note: the pointer must retain its value all the time!!!

      typedef void (*RequestHandler_t)(void * arg, Request * request, Response * response, const Route * route);
      void addHandler(const char * method, const char * route, unsigned int flags, RequestHandler_t handler, void * arg); //the route pointer must retain its value all the time!

      // void setPermissionLevel(unsigned int level);

      //flags to be passed to addHandler
      static constexpr unsigned int HANDLER_FLAGS_RECV_CHUNKED = (1u << 31); //process the request in junks instead "atomic" (this saves heap memory)


      class Route
      {
      friend class HttpServer;
      private:
         Route(const char * method, const char * url, unsigned int flags, RequestHandler_t handler, void * arg)
          : next(nullptr), method(method), url(url), flags(flags), handler(handler), arg(arg) { }
         bool match(Request * request);
      public:
         inline const char * getMethod() const { return method; }
         inline const char * getUrl() const { return url; }

      private:
         Route * next; //single linked list
         const char * method; //GET, PUT, POST, DELETE
         const char * url;  //can be a regex
         unsigned int flags;
         RequestHandler_t handler;
         void * arg;
      };


   private:
      static void eventHandler(struct mg_connection * connection, int event, void * data, void * thiz);
      void requestHandler(struct mg_connection * connection, Request * request, bool isChunk);

      Manager * manager;
      struct mg_connection * connection;
      Route * routes;
      struct {
         struct mg_http_serve_opts opts; //contains path to "served directory"
         // unsigned int permission;
      } serveDirectory;
      // unsigned int permissionMask; //1<<permissionLevel
      const char * cert;
      const char * privateKey;
   };



   class WsConnection : protected Connection
   {
   // friend class Manager;

   public:
      class Message : public mg_ws_message
      {
      public:
         typedef enum
         {
            TYPE_CONTINUE = 0,
            TYPE_TEXT = 1,
            TYPE_BINARY = 2,
            TYPE_CLOSE = 8,
            TYPE_PING = 9,
            TYPE_PONG = 10,
         } Type_t;

         inline Type_t type() const { return (Type_t)(flags & 0x0F); }
         inline const void * data() const { return mg_ws_message::data.ptr; }
         inline const char * cstr() const { return (const char *)mg_ws_message::data.ptr; } //return as string. may *NOT* be zero terminated
         inline unsigned int length() const { return mg_ws_message::data.len; }
      };


   private:
      WsConnection(); //private as user shall use the factory function Manager::ws_connect()!
      WsConnection(struct mg_connection * con)
      {
         connection = con;
         manager =(Manager *)con->mgr->userdata;
         connection->reference_cnt = 1; //this prevents the underlying connection to be deleted, while i hold a pointer to it!
         queue = nullptr;
         connectParams = nullptr;
      }


   public:
      typedef void (*MessageRecv_t)(void * arg, const Message * msg, struct mg_connection * connection);


      //headers must be either null or a string-sequence of tokens like "key: value\r\n".
      //it shall define at least the websocket protocol, e.g. "Sec-WebSocket-Protocol: SHTP\r\n"
      int open(const char * url, const char * header, MessageRecv_t _recv, void * arg); //client side open - used after Manager::ws_connect; On success it returns 101 (HTTP status code: Switching Protocols)

      static WsConnection * open(HttpServer::Request * request, HttpServer::Response * response, MessageRecv_t _recv, void * arg); //server side open - called by webserver

      inline bool isOpen() const { return (connection->is_websocket && !connection->is_draining && !connection->is_closing); }

      int send(const void * data, unsigned int len = 0, Message::Type_t type = Message::TYPE_TEXT);

      //helper
      static int send(struct mg_connection * connection, const void * data, unsigned int len = 0, Message::Type_t type = Message::TYPE_TEXT);

#ifdef MONGOOSE_OOI_CJSON_PTR_SUPPORT
      int send(const ConstCjsonPtr& json)
      {
         CjsonPtrStr body = json.toDynamicString(); //stringify json
         return send(body.cstr(), body.length(), Message::TYPE_TEXT);
      }
#endif
   };






   class SseConnection : protected Connection
   {
   private:
      SseConnection(); //nobody shall be able to construct such an object
      SseConnection(struct mg_connection * con)
      {
         connection = con;
         manager =(Manager *)con->mgr->userdata;
         connection->reference_cnt = 1; //this prevents the underlying connection to be deleted, while i hold a pointer to it!
         queue = nullptr;
         connectParams = nullptr;
      }

   public:
      static SseConnection * open(HttpServer::Response * response); //server side open - called by webserver
      inline bool isOpen() const { return (connection && !connection->is_closing); }

      int send(const char * text);

#ifdef MONGOOSE_OOI_CJSON_PTR_SUPPORT
      int send(const ConstCjsonPtr& json)
      {
         CjsonPtrStr body = json.toDynamicString(); //stringify json
         return send(body.cstr());
      }
#endif
   };



   //MQTT client (MQTT 3.1.1, QoS 0, no TLS). Non-blocking: connect() starts the connection, the state changes
   //are reported by the callback. Keep-alive pings and timeouts are handled internally (in the mongoose task).
   //All methods may be called from any task (they take the manager lock), the callback is called in the mongoose task.
   class MqttClient
   {
   public:
      typedef struct
      {
         const char * url;          //e.g. "mqtt://192.168.1.10:1883" or "mqtt://broker.local:1883"
         const char * clientId;     //null or empty: random client id
         const char * user;         //null or empty: no user
         const char * password;     //null or empty: no password
         const char * willTopic;    //last will (null or empty: none)
         const char * willMessage;
         bool willRetain;
         uint16_t keepalive;        //seconds (0: 60 s)
         uint16_t connectTimeout;   //seconds until the CONNACK must be received (0: 10 s)
      } Options_t;

      typedef enum
      {
         STATE_IDLE = 0,            //no connection
         STATE_CONNECTING,          //TCP connect / login in progress
         STATE_CONNECTED,           //CONNACK ok
      } State_t;

      typedef void (*StateChange_t)(void * arg, State_t state, int reason); //reason: CONNACK code, or -1 (error, timeout, closed)

      MqttClient(Manager * manager, StateChange_t callback = nullptr, void * arg = nullptr);
      ~MqttClient();

      int connect(const Options_t * opts);   //close an existing connection, start a new one. 0: started, -1: failed
      void disconnect();                     //graceful disconnect (DISCONNECT, i.e. without last will)
      inline State_t state() const { return _state; }
      inline bool isConnected() const { return (_state == STATE_CONNECTED); }

      //publish with QoS 0. 0: ok, -1: not connected, -2: send buffer full (message dropped)
      int publish(const char * topic, const void * message, unsigned int len, bool retain = false);
      inline int publish(const char * topic, const char * message, bool retain = false)
      {
         return publish(topic, message, strlen(message), retain);
      }

      static constexpr unsigned int SEND_BUFFER_LIMIT = 2048; //publish() drops messages, if more data is pending

   private:
      static void eventHandler(struct mg_connection * connection, int event, void * data, void * thiz);
      void _eventHandler(struct mg_connection * connection, int event, void * data);
      void setState(State_t state, int reason);
      void close();

      Manager * manager;
      struct mg_connection * connection;
      StateChange_t callback;
      void * arg;
      volatile State_t _state;
      uint64_t connectMs;     //start of the connection attempt
      uint64_t lastTxMs;      //last packet sent
      uint64_t lastRxMs;      //last packet received
      uint16_t keepalive;     //s
      uint16_t connectTimeout;//s
   };

} //namespace Mongoose


/* -- Global Variables ---------------------------------------------------- */


/* -- Function Prototypes ------------------------------------------------- */

/* -- Implementation ------------------------------------------------------ */




#endif