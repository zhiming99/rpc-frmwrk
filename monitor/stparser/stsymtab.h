/*
 * =====================================================================================
 *
 *       Filename:  stsymtab.h
 *
 *    Description:  Symbol table for the Structured Text semantic phase
 *
 *        Version:  1.0
 *        Created:  09/05/2026
 *       Revision:  none
 *       Compiler:  gcc
 *
 *         Author:  Ming Zhi( woodhead99@gmail.com )
 *   Organization:
 *
 *      Copyright:  2026 Ming Zhi( woodhead99@gmail.com )
 *
 *        License:  Licensed under GPL-3.0. You may not use this file except in
 *                  compliance with the License. You may find a copy of the
 *                  License at 'http://www.gnu.org/licenses/gpl-3.0.html'
 *
 * =====================================================================================
 */

#pragma once

#include <map>
#include <deque>
#include <unordered_map>
#include "rpc.h"
#include "stast.h"
#include "astnodes.h"

#define GLOBAL_SCOPE_MARK "@"
/**
 * @brief What kind of entity a symbol represents
 */
namespace stc
{

/**
 * @brief What kind of lexical scope a CStScope represents
 */
enum enumScopeKind {
    scopeInvalid = -1,
    scopeGlobal = 0,  // the root scope, holds globals and top-level decls
    scopeNamespace,   // NAMESPACE...END_NAMESPACE
    scopePou,         // PROGRAM/FUNCTION/FUNCTION_BLOCK/CLASS
    scopeStruct,      // STRUCT member fields
    scopeInterface,   // INTERFACE
    scopeMethod,      // fb/class methods
};

struct CStScope;

// Token classification types for tracking your structural markers
enum class ECStVirtualTokenType
{
    None,
    EndIncludeMarker
};

struct CStToken
{
    // Pointer to the raw underlying ANTLR token
    // generated during the lexer pass
    antlr4::Token*       m_pOriginalToken = nullptr;

    // The exact file index inside the include file
    // stack. -1 represents the root source file to
    // parse.
    gint32               m_iFileIdx       = -1;

    // Continuous adjusted global line counter across
    // all included files
    size_t               m_stVirtualLine  = 0;

    // The true, real physical line number inside its
    // original source file
    size_t               m_stOrigLine     = 0;

    // The physical column character offset position
    // inside its original source file
    size_t               m_stCharPos      = 0;

    // Identifies if this is an injected structural
    // marker rather than standard source code
    ECStVirtualTokenType m_eVirtualType   =
        ECStVirtualTokenType::None;

    // Stores custom rewritten pragma payload text
    // (e.g., "{endincl 'path/to/file.st'}")
    std::string          m_strMarkerPath;

    std::shared_ptr<antlr4::CommonToken> m_pBackup;

    CStToken()
    {}

};


/**
 * @brief One declared entity, e.g. a variable, a data
 * type or a POU
 *
 * The symbol does not duplicate the declaration info:
 * m_pDeclNode points at the AST node (CStVarDeclNode,
 * CStTypeDecl, CStPouDeclNode, CStNamespaceDecl,
 * CStEnumValueNode, ...), which carries the type, the
 * initial value and the source location. The fields
 * below are the lookup keys and the cheap-to-read
 * summary the semantic phase needs on its hot paths.
 */
class CStSymbol : public rpcf::CObjBase
{
    public:
    std::string m_strName;
    enumSymKind m_eKind;

    // for symVariable: copied from
    // CStVarDeclNode::m_eCategory so callers can
    // filter input/output/inout/external without
    // casting to the decl node
    CStVarDeclNode::enumVarCategory m_eCategory;

    // declared data type name, e.g. "INT", or
    // "Counter" for an FB instance declared as
    // 'counter : Counter'. Cached at declare time so
    // the by-type lookups don't have to walk the type
    // node.  Empty when not applicable, e.g.
    // namespaces.
    std::string m_strTypeName;

    // the AST declaration node that introduced this
    // symbol
    // ObjPtr m_pDeclNode;
    rpcf::HANDLE m_hDeclNode = INVALID_HANDLE;

    // the scope that holds this symbol
    CStScope* m_pScope;

    // for symbols that open a scope of their own
    // (namespace, POU, struct type, interface): the
    // scope holding their members, so member access
    // like 'fbInst.count' or 'Pump.Start' can resolve
    // through the symbol. Null otherwise.
    CStScope* m_pDefScope;

    antlr4::Token* m_pStart = nullptr;
    antlr4::Token* m_pStop = nullptr;

    bool m_bResolved = false;
    gint32 m_iSeqNo = -1;

    typedef CObjBase super;
    CStSymbol() : super(),
        m_eKind( symUnknown ),
        m_eCategory( CStVarDeclNode::vcLocal ),
        m_pScope( nullptr ),
        m_pDefScope( nullptr )
    { SetClassId( clsid( CStSymbol ) ); }

    std::string GetSymbolInfo() const
    {
        const char* szKind = "unknown";
        switch( m_eKind )
        {
        case symVariable:
            szKind = "variable";
            break;
        case symEnumValue:
            szKind = "enum-value";
            break;
        case symDataType:
            szKind = "data-type";
            break;
        case symProgram:
            szKind = "program";
            break;
        case symFunctionBlock:
            szKind = "function-block";
            break;
        case symFunction:
            szKind = "function";
            break;
        case symMethod:
            szKind = "method";
            break;
        case symInterface:
            szKind = "interface";
            break;
        case symNamespace:
            szKind = "namespace";
            break;
        case symClass:
            szKind = "class";
            break;
        case symProperty:
            szKind = "property";
            break;
        case symAccess:
            szKind = "access";
            break;
        case symResource:
            szKind = "resource";
            break;
        case symTask:
            szKind = "task";
            break;
        default:
            break;
        }
        std::string strInfo =
            m_strName + " : " + szKind;
        if( !m_strTypeName.empty() )
            strInfo += " : " + m_strTypeName;
        return strInfo;
    }

    inline void SetTokens(
        antlr4::Token* pStart,
        antlr4::Token* pStop )
    { m_pStart = pStart, m_pStop = pStop; }

    antlr4::Token* Start()
    { return m_pStart; }

    antlr4::Token* Stop()
    { return m_pStop; }

    inline void SetResolved()
    { m_bResolved = true; }

    inline bool IsReserved() const
    { return m_bResolved; }

    ObjPtr GetDeclNode() const;
};

typedef CAutoPtr<clsid( CStSymbol ), CStSymbol> SymPtr;
typedef std::vector< SymPtr > SymVector;

/**
 * @brief A lexical scope holding named symbols
 *
 * Scopes form a tree via m_pParent/m_mapChildren and are owned by
 * CStSymbolTable (allocated in a deque, so pointers stay valid).
 * Symbols themselves are SymPtr-managed CObjBase objects.
 */
struct CStScope;
typedef CAutoPtr< clsid( CStScope ), CStScope > ScopePtr;

using USINGS_ARR=std::vector<ObjPtr>;
struct CStScope : public CObjBase
{
    enumScopeKind m_eKind;
    std::string m_strName;
    CStScope* m_pParent;

    // the symbol representation of this scope;
    SymPtr m_pSymbol;
    // name -> symbols; a vector per name leaves room
    // for overloaded functions, which share the same
    // name
    std::map< std::string, SymVector > m_mapSymbols;

    // child scopes by name (namespaces, POUs,
    // structs), used by the qualified lookups; symbols
    // are checked for duplicates at declare time,
    // which keeps these names unique
    std::map< std::string, ScopePtr > m_mapChildren;

    std::vector< USINGS_ARR > m_vecUsingsArrs;

    CStScope() : m_eKind( scopeInvalid ),
        m_pParent( nullptr )
    {}

    /**
     * @brief Add a symbol to this scope
     *
     * @return false on a duplicate name. Exception: functions may
     *         share a name with functions (overloads).
     */
    gint32 AddSymbol( SymPtr pSymbol );

    //! first symbol with this name, or a null SymPtr
    SymPtr LookupLocal( const std::string& strName ) const
    {
        auto itr = m_mapSymbols.find( strName );
        if( itr == m_mapSymbols.end() ||
            itr->second.empty() )
            return SymPtr();
        return itr->second.front();
    }

    //! all candidates with this name, incl. overloads
    void GetAllLocal(
        const std::string& strName, SymVector& vecOut ) const
    {
        auto itr = m_mapSymbols.find( strName );
        if( itr == m_mapSymbols.end() )
            return;
        vecOut.insert( vecOut.end(),
            itr->second.begin(), itr->second.end() );
        return;
    }

    void AddChild( ScopePtr pChild )
    {
        if( pChild.IsEmpty() )
            return;
        pChild->m_pParent = this;
        m_mapChildren[ pChild->m_strName ] = pChild;
        return;
    }

    ScopePtr GetChild( const std::string& strName ) const
    {
        auto itr = m_mapChildren.find( strName );
        if( itr == m_mapChildren.end() )
            return ScopePtr();
        return itr->second;
    }
    ScopePtr GetChild( const std::string& strName )
    {
        auto itr = m_mapChildren.find( strName );
        if( itr == m_mapChildren.end() )
            return ScopePtr();
        return itr->second;
    }

    inline void PushUsingArr(
        const USINGS_ARR& vecUsings )
    {
        if( vecUsings.size() )
            m_vecUsingsArrs.push_back( vecUsings );
    }

    inline void PopUsingArr()
    {
        if( m_vecUsingsArrs.size() )
            m_vecUsingsArrs.pop_back();
    }
    inline CStScope* GetParent()
    { return m_pParent; }
};

/**
 * @brief The symbol table facade used by the semantic phase
 *
 * Owns all scopes and keeps a stack of the open
 * lexical scopes. The global scope is always the
 * bottom of the stack, so Lookup() walks the full
 * chain: current scope -> ... -> globals.
 *
 * Typical use while walking the AST:
 *
 *     CStSymbolTable oTab;
 *     // entering PROGRAM Pump
 *     oTab.PushScope( scopePou, "Pump" );
 *     oTab.Declare( "nLevel", symVariable, pDeclNode, "INT",
 *         CStVarDeclNode::vcInput );
 *     SymPtr pSym = oTab.Lookup( "nLevel" );   // found in this POU
 *     oTab.Lookup( "gBuzzer" );                // falls through to global
 *     oTab.PopScope();
 *     // ... and later, from anywhere:
 *     oTab.FindByDataType( "Counter", vec );   // all FB instances
 *
 * Note on namespaces: 'using' directives are applied
 * by the semantic phase, either by temporarily pushing
 * the referenced namespace scopes around a POU body,
 * or by calling LookupQualified().
 */
using RESOLVE_FUNC = gint32 ( * )( ObjPtr& pObj, void* pctx );
class CStSymbolTable
{
public:
    typedef std::vector< ScopePtr > ScopeStack;

private:
    // all scopes live here; deque keeps addresses
    // stable on growth
    std::deque< ScopePtr > m_dequeScopes;
    ScopePtr m_pGlobal;
    ScopeStack m_stackScopes;
    std::unordered_map< ObjPtr, RESOLVE_FUNC  > m_mapUnresolved;
    std::deque< ObjPtr > m_queUnresolvedSeq;
    gint32 m_iSeqNo = 0;
    std::vector< CStSymbol* > m_vecSymSeq;

    ScopePtr NewScopeInternal(
        enumScopeKind eKind,
        const std::string& strName );

    static void WalkByKind(
        CStScope* pScope,
        enumSymKind eKind,
        bool bRecurse,
        SymVector& vecOut );

    static void WalkByDataType(
        CStScope* pScope,
        const std::string& strTypeName,
        bool bRecurse,
        SymVector& vecOut );

    static void DumpScope( CStScope* pScope,
        gint32 iDepth, std::string& strOut );

public:
    CStSymbolTable();

    ScopePtr GetGlobalScope()
    { return m_pGlobal; }

    const ScopePtr GetCurrentScope() const
    {
        if( m_stackScopes.empty() )
            return ScopePtr();
        return m_stackScopes.back();
    }
    ScopePtr GetCurrentScope()
    {
        if( m_stackScopes.empty() )
            return ScopePtr();
        return m_stackScopes.back();
    }

    //! open a scope; the caller must PopScope() at scope end
    ScopePtr PushScope(
        enumScopeKind eKind, const std::string& strName )
    {
        auto pParent = GetCurrentScope();
        auto pScope = NewScopeInternal( eKind, strName );
        pScope->m_pParent = pParent;
        if( !pParent.IsEmpty() )
            pParent->AddChild( pScope );
        m_stackScopes.push_back( pScope );
        return pScope;
    }

    void PushScope( ScopePtr pScope )
    {
        if( pScope.IsEmpty() )
            return;
        if( m_stackScopes.size() )
            pScope->m_pParent = m_stackScopes.back();
        m_stackScopes.push_back( pScope );
        return;
    }

    //! close the innermost scope; the global scope is never popped
    void PopScope()
    {
        if( m_stackScopes.size() > 1 )
            m_stackScopes.pop_back();
        return;
    }

    /**
     * @brief Declare a symbol in the current scope
     *
     * @param pDeclNode the AST declaration node, kept as back link
     * @param strTypeName the declared data type name, see
     *                    CStSymbol::m_strTypeName
     * @param pSym the new symbol, or a null SymPtr on a duplicate name
     * @return 0 on success, or -EEXIST if name duplicated, with pSym for the duplicated name.
     *         
     */
    gint32 Declare(
        const std::string& strName,
        enumSymKind eKind,
        ObjPtr pDeclNode,
        SymPtr& pSym,
        const std::string& strTypeName = std::string(),
        CStVarDeclNode::enumVarCategory eCategory = CStVarDeclNode::vcLocal );

    /**
     * @brief Declare a symbol that opens a scope of
     * its own
     *
     * Use for namespaces, POUs, struct types and
     * interfaces: the symbol is declared in the
     * current scope and the new scope is pushed and
     * linked to CStSymbol::m_pDefScope, so qualified
     * and member lookups can reach the members.
     * PopScope() at scope end.
     */
    SymPtr DeclareScopeOwner(
        enumSymKind eKind,
        enumScopeKind eScopeKind,
        const std::string& strName,
        ObjPtr pDeclNode );

    /**
     * @brief Declare a scope owner and attach its USING list
     *
     * The scope created (or re-entered) by the call above does
     * not carry the unit's USING directives by itself.  This
     * overload pushes them onto the scope that is current after
     * the declaration, i.e. the scope the unit's members are
     * declared in, so name lookups inside the unit honour them.
     *
     * PopScope() alone is enough at scope end: the array lives
     * on the scope object and goes away with it.
     */
    SymPtr DeclareScopeOwner(
        enumSymKind eKind,
        enumScopeKind eScopeKind,
        const std::string& strName,
        ObjPtr pDeclNode,
        const USINGS_ARR& vecUsings );

    //! lookup by name, walking the lexical chain up to the globals
    SymPtr Lookup( const std::string& strName ) const;

    //! all candidates along the lexical chain, incl. overloads
    void LookupAll(
        const std::string& strName,
        SymVector& vecOut ) const;

    //! all candidates of current scope
    void LookupAllLocal(
        const std::string& strName,
        SymVector& vecOut ) const;

    void LookupAllLocal(
        const std::string& strName,
        ScopePtr pScope,
        SymVector& vecOut ) const;

    //! lookup in one scope only, no chain walk
    SymPtr LookupLocal(
        const std::string& strName,
        ScopePtr pScope = nullptr ) const;

    /**
     * @brief Lookup a qualified name, e.g. 'Pump.Start' or '::Msg'
     *
     * Each part after the first is looked up in the scope opened by
     * the previous symbol (namespace -> namespace, POU -> methods,
     * struct type -> fields).
     *
     * @param bAbsolute start at the global scope ('::a.b') instead
     *                  of the lexical chain
     */
    SymPtr LookupQualified(
        const std::vector< std::string >& vecNames,
        bool bAbsolute = false ) const;

    SymPtr LookupQualified(
        const std::string& strFullName,
        bool bAbsolute = false ) const;

    std::vector<std::string>
        BreakdownQualified(
        const std::string& strFullName) const;

    //! symbols of a kind in one scope (default: the current scope)
    void FindByKind(
        enumSymKind eKind,
        SymVector& vecOut,
        CStScope* pScope = nullptr );

    //! symbols of a kind in a scope subtree (default: the globals)
    void FindByKindAll(
        enumSymKind eKind,
        SymVector& vecOut,
        CStScope* pScope = nullptr );

    //! symbols of a data type in one scope, e.g. all 'Counter'
    //! instances (default: the current scope)
    void FindByDataType(
        const std::string& strTypeName,
        SymVector& vecOut,
        CStScope* pScope = nullptr );

    //! symbols of a data type in a scope subtree (default: globals)
    void FindByDataTypeAll(
        const std::string& strTypeName,
        SymVector& vecOut,
        CStScope* pScope = nullptr );

    //! indented scope tree listing, for debugging the semantic phase
    std::string Dump();

    /**
     * @brief Queue a node for a deferred resolving retry
     *
     * Only *declaration-level* nodes belong here: the ones
     * created while parsing whose resolution may depend on a
     * name declared later in the same unit, and whose retry can
     * re-run a self-contained subtree.  Today that means
     * CStTypeDeclNode (via ResolveTypeDecl), CStDataTypeDeclNode
     * and CStNamespaceDecl (their USING lists), plus the POU and
     * variable declaration nodes once they build ASTs.
     *
     * Expression and statement nodes must never be queued:
     * CStExpressionNode, CStSymbolicVariableRef,
     * CStMemberAccessExpr, CStSubscriptList, initializers, etc.
     * are resolved as part of an owning declaration's subtree,
     * so a failure there is returned to that owner, which is the
     * entry already present in the map.  The semantic pass also
     * resolves expression bodies only after all declarations are
     * complete, so a failure there is reported, not retried.
     *
     * Registering the same node twice is a no-op; the first
     * closure stays queued.
     */
    gint32 AddUnsolved( ObjPtr pCtx,
        RESOLVE_FUNC resolve,
        CStSymbol* pSym = nullptr );

    // readd a symbol to the last of the unresolved queue
    gint32 ReaddUnsolved(
        ObjPtr pCtx,
        RESOLVE_FUNC resolve,
        CStSymbol* pSym );

    //! drop a node from the retry map; call it on success
    void AddSolved(
        ObjPtr pCtx, CStSymbol* pSym );
};

}

