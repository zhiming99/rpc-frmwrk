/*
 * =====================================================================================
 *
 *       Filename:  stclsids.h
 *
 *    Description:  declarations of classids for ST parser classes 
 *
 *        Version:  1.0
 *        Created:  05/15/2026 11:11:38 AM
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
#include "rpc.h"
#include "objfctry.h"
namespace rpcf
{ 

typedef enum 
{
    DECL_CLSID( CLValueVariableInstPath ) = clsid( ClassFactoryStart ) + 100,
    DECL_CLSID( CLValueVariableDataMember ),
    DECL_CLSID( CLValueVariableDefPtr ),
    DECL_CLSID( CLValueVariableArrayAccess ),

    // AST Expression Nodes
    DECL_CLSID( CStLiteralExpr ),
    DECL_CLSID( CStIdentifierExpr ),
    DECL_CLSID( CStDirectAddressNode ),
    DECL_CLSID( CStBinaryExpr ),
    DECL_CLSID( CStUnaryExpr ),
    DECL_CLSID( CStCallExpr ),
    DECL_CLSID( CStArgListNode ),
    DECL_CLSID( CStSubscriptList ),
    DECL_CLSID( CStMemberAccessExpr ),
    DECL_CLSID( CStInvocationExpr ),
    DECL_CLSID( CStDereferenceExpr ),
    DECL_CLSID( CStPointerMemberExpr ),
    DECL_CLSID( CStLValueNode ),
    DECL_CLSID( CStLValueExtNode ),
    DECL_CLSID( CStInstancePathNode ),
    DECL_CLSID( CStExpressionNode ),
    DECL_CLSID( CStPrimaryExprNode ),
    DECL_CLSID( CStSubrangeNode ),
    DECL_CLSID( CStSubrangeListNode ),
    DECL_CLSID( CStStmtListNode ),
    DECL_CLSID( CStIfBranchListNode ),

    // AST Type Nodes
    DECL_CLSID( CStConstValueNode ),
    DECL_CLSID( CStStructTypeDeclNode ),
    DECL_CLSID( CStEnumValueRef ),
    DECL_CLSID( CStNamedvalValueRef ),
    DECL_CLSID( CStAmbiguousValueRef ),
    DECL_CLSID( CStSymbolicVariableRef ),
    DECL_CLSID( CStDataTypeDeclNode ),
    DECL_CLSID( CStTypeDeclNode ),
    DECL_CLSID( CStAmbiguousTypeDeclNode ),
    DECL_CLSID( CStSimpleTypeDeclNode ),
    DECL_CLSID( CStSubrangeTypeDeclNode ),
    DECL_CLSID( CStArrayTypeDeclNode ),
    DECL_CLSID( CStStringTypeDeclNode ),
    DECL_CLSID( CStNamedvalTypeDeclNode ),
    DECL_CLSID( CStEnumTypeDeclNode ),
    DECL_CLSID( CStRefTypeDeclNode ),
    DECL_CLSID( CStTypeDefinitionBlockNode ),
    DECL_CLSID( CStPointerTypeNode ),
    DECL_CLSID( CStReferenceTypeNode ),
    DECL_CLSID( CStDerivedTypeNode ),

    // AST Variable Declaration
    DECL_CLSID( CStVarDeclNode ),

    // AST Statement Nodes
    DECL_CLSID( CStAssignStmt ),
    DECL_CLSID( CStCallStmt ),
    DECL_CLSID( CStIfStmt ),
    DECL_CLSID( CStForStmt ),
    DECL_CLSID( CStWhileStmt ),
    DECL_CLSID( CStRepeatStmt ),
    DECL_CLSID( CStCaseStmt ),
    DECL_CLSID( CStPragmaStmt ),

    // AST POU Declaration Nodes
    DECL_CLSID( CStProgramDecl ),
    DECL_CLSID( CStFunctionBlockDecl ),
    DECL_CLSID( CStFunctionDecl ),
    DECL_CLSID( CStMethodDecl ),
    DECL_CLSID( CStMethodPrototype ),
    DECL_CLSID( CStClassDecl ),
    DECL_CLSID( CStPropertyDecl ),
    DECL_CLSID( CStPropertyPrototype ),

    // AST Other Declaration Nodes
    DECL_CLSID( CStNamespaceDecl ),
    DECL_CLSID( CStInterfaceDecl ),
    DECL_CLSID( CStVarConfigDecl ),
    DECL_CLSID( CStTaskConfigNode ),
    DECL_CLSID( CStTaskConfigListNode ),
    DECL_CLSID( CStUsingDirective ),
    DECL_CLSID( CStAccessDeclNode ),
    DECL_CLSID( CStAccessDeclListNode ),
    DECL_CLSID( CStAccessDeclsNode ),
    DECL_CLSID( CStGlobalVarDeclsNode ),
    DECL_CLSID( CStConfigDeclNode ),
    DECL_CLSID( CStDeclsNode ),
    DECL_CLSID( CStSingleResourceDeclNode ),
    DECL_CLSID( CStResourceDeclNode ),
    DECL_CLSID( CStResourceDeclListNode ),
    DECL_CLSID( CStResourceSectionNode ),
    DECL_CLSID( CStInitialValueNode ),
    DECL_CLSID( CStArrayInitNode ),
    DECL_CLSID( CStArrayRepeatNode ),
    DECL_CLSID( CStStructInitNode ),
    DECL_CLSID( CStIdentifierListNode ),
    DECL_CLSID( CStVarDeclListNode ),
    DECL_CLSID( CStMethodDeclListNode ),
    DECL_CLSID( CStCaseBranchListNode ),
    DECL_CLSID( CStVarConfigListNode ),
    DECL_CLSID( CStProgConfigListNode ),
    DECL_CLSID( CStProgConfigNode ),
    DECL_CLSID( CStSymbolicVarNode ),
    DECL_CLSID( CStFbTaskNode ),
    DECL_CLSID( CStProgCnxnNode ),
    DECL_CLSID( CStProgConfElemNode ),

    // AST Root Node
    DECL_CLSID( CStRootNode ),

    // Symbol table
    DECL_CLSID( CStSymbol ),
    DECL_CLSID( CStScope ),

}EnumSTParserClsid;

}
